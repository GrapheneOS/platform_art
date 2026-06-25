/*
 * Copyright (C) 2026 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

#include "time_based_gc_trigger.h"

#include <gtest/gtest.h>

#include "base/globals.h"
#include "base/time_utils.h"
#include "com_android_art_rw_flags.h"

namespace art HIDDEN {
namespace gc {

// Helper class that simulates the same interaction the Heap class is supposed to have with
// TimeBasedGcTrigger.
class TestHeap {
 public:
  TestHeap(bool time_based_gc_enabled,
           double memory_gc_cost_factor,
           double total_memory_kb,
           size_t growth_limit)
      : trigger_(time_based_gc_enabled, memory_gc_cost_factor, total_memory_kb),
        concurrent_start_bytes_(growth_limit) {}

  // Allocate the given number of bytes.
  // Handles requests for threshold checks from the GC trigger automatically, but the caller has
  // to respond to any requests for GCs as desired.
  TimeBasedGcTrigger::NeedGc Alloc(size_t size) {
    bytes_allocated_ += size;
    TimeBasedGcTrigger::NeedGc need_gc =
        trigger_.ShouldConcurrentGCForJava(bytes_allocated_, concurrent_start_bytes_, now_);
    if (need_gc == TimeBasedGcTrigger::kNeedGcThresholdCheck) {
      next_threshold_check_ = now_;
      trigger_.ThresholdCheckScheduled(next_threshold_check_, 0);
    }
    return need_gc;
  }

  // Wait for the given number of nanoseconds to pass or for GC to be requested. Processes
  // requested threshold checks in the meantime.  The number of threshold checks is returned if
  // requested.
  TimeBasedGcTrigger::NeedGc Wait(uint64_t ns, /*out*/ size_t* num_threshold_checks = nullptr) {
    uint64_t end = now_ + ns;
    size_t checks = 0;
    while (now_ < end) {
      // Do a time based GC check if requested.
      if (next_threshold_check_ <= now_) {
        next_threshold_check_ = std::numeric_limits<uint64_t>::max();
        TimeBasedGcTrigger::NeedGc need_gc =
            trigger_.ThresholdCheck(bytes_allocated_, &next_threshold_check_, now_);
        checks++;
        if (need_gc == TimeBasedGcTrigger::kNeedGc || need_gc == TimeBasedGcTrigger::kNeedFullGc) {
          if (num_threshold_checks != nullptr) {
            *num_threshold_checks = checks;
          }
          return need_gc;
        }
        trigger_.ThresholdCheckScheduled(next_threshold_check_, bytes_allocated_);
      }

      now_ = std::min(end, next_threshold_check_);
    }

    if (num_threshold_checks != nullptr) {
      *num_threshold_checks = checks;
    }
    return TimeBasedGcTrigger::kNoNeedGc;
  }

  void StartGc() {
    start_gc_time_ = now_;
    start_gc_bytes_allocated_ = bytes_allocated_;
  }

  void FinishGc(bool full, size_t bytes_freed, size_t native_bytes) {
    uint64_t duration_ms = NsToMs(now_ - start_gc_time_);
    trigger_.GcCompleted(full,
                         start_gc_time_,
                         start_gc_bytes_allocated_ - bytes_freed,
                         native_bytes,
                         duration_ms,
                         now_);
    next_threshold_check_ = now_;
    trigger_.ThresholdCheckScheduled(now_, 0);
    bytes_allocated_ -= bytes_freed;
  }

  void SetConcurrentStartBytes(size_t concurrent_start_bytes) {
    concurrent_start_bytes_ = concurrent_start_bytes;
  }

  uint64_t Now() const { return now_; }

  TimeBasedGcTrigger trigger_;

 private:
  size_t bytes_allocated_ = 0;
  uint64_t now_ = 0;
  uint64_t next_threshold_check_ = std::numeric_limits<uint64_t>::max();
  size_t concurrent_start_bytes_;
  uint64_t start_gc_time_;
  size_t start_gc_bytes_allocated_;
};

TEST(TimeBasedGcTriggerTest, AllocTrigger) {
  TestHeap heap(true, 1.0, 8.0 * GB / KB, 256 * MB);

  EXPECT_TRUE(heap.trigger_.IsEnabled());
  EXPECT_FALSE(heap.trigger_.IsActive());

  // Before time based GC triggering is active, calls to ShouldConcurrentGCForJava should work and
  // rely on concurrent_start_bytes_ for triggering GC.
  heap.SetConcurrentStartBytes(10 * MB);
  EXPECT_EQ(TimeBasedGcTrigger::kNoNeedGc, heap.Wait(MsToNs(10)));
  EXPECT_EQ(TimeBasedGcTrigger::kNoNeedGc, heap.Alloc(2 * MB));
  EXPECT_EQ(TimeBasedGcTrigger::kNoNeedGc, heap.Wait(MsToNs(10)));
  EXPECT_EQ(TimeBasedGcTrigger::kNoNeedGc, heap.Alloc(6 * MB));
  EXPECT_EQ(TimeBasedGcTrigger::kNoNeedGc, heap.Wait(MsToNs(10)));
  EXPECT_EQ(TimeBasedGcTrigger::kNeedGc, heap.Alloc(4 * MB));

  // After the first GC, time based GC triggering should become active.
  heap.StartGc();
  heap.Wait(MsToNs(200));
  heap.FinishGc(true, 11 * MB, 1 * MB);
  heap.SetConcurrentStartBytes(256 * MB);

  EXPECT_TRUE(heap.trigger_.IsActive());

  // Say we allocate at a steady rate of 1MB every 100ms from the start of the last GC. We would
  // expect GC to happen after 128 1MB allocations:
  //  128 * 100 = 12800 ms of total CPU time
  //  200 / 12800 = 0.015625 fraction of a core spent doing GC.
  //  128 MB total memory alloated.
  //  128 MB / 8 GB = 0.015625 fraction of memory saved doing GC.
  //
  // Note: The result can get off a little depending how exactly the implementation decides to
  // measure things. A little leniency is okay here if the test needs to be updated for changes to
  // the implementation.
  int iters = 0;
  TimeBasedGcTrigger::NeedGc need_gc = TimeBasedGcTrigger::kNoNeedGc;
  while (iters < 200) {
    iters++;
    need_gc = heap.Alloc(1 * MB);
    if (need_gc == TimeBasedGcTrigger::kNeedGc || need_gc == TimeBasedGcTrigger::kNeedFullGc) {
      break;
    }

    need_gc = heap.Wait(MsToNs(100));
    if (need_gc == TimeBasedGcTrigger::kNeedGc || need_gc == TimeBasedGcTrigger::kNeedFullGc) {
      break;
    }
  }
  EXPECT_NEAR(128, iters, 2);
}

TEST(TimeBasedGcTriggerTest, TimeTrigger) {
  TestHeap heap(true, 1.0, 8.0 * GB / KB, 256 * MB);

  uint64_t start = heap.Now();
  heap.Alloc(1 * MB);
  heap.StartGc();
  heap.Wait(MsToNs(200));
  heap.FinishGc(true, 0 * MB, 1 * MB);

  // Allocate a bunch all at once, then go idle and make sure we trigger GC eventually after
  // enough time has passed.
  // 50MB / 8GB = 0.006103515625 fraction of device memory.
  // 200ms / 32768ms = 0.006103515625 fraction of CPU time.
  // So we expect GC to trigger after 32768ms from the start of the last GC.
  uint64_t time_to_next_gc = MsToNs(32768);
  if (com::android::art::rw::flags::time_based_gc_triggering_via_integral()) {
    // The threshold is cut in half in this case to make average memory comparable to half of max
    // memory assuming constant allocation rate.
    time_to_next_gc /= 2;

    // And we don't count time during the GC for the purposes of averaging.
    // TODO: Maybe we should?
    time_to_next_gc += MsToNs(200);
  }

  TimeBasedGcTrigger::NeedGc need_gc;
  need_gc = heap.Alloc(50 * MB);
  EXPECT_EQ(TimeBasedGcTrigger::kNoNeedGc, need_gc);

  // Wait for a while for it to GC.
  size_t threshold_checks = 0;
  need_gc = heap.Wait(time_to_next_gc + MsToNs(100), &threshold_checks);
  EXPECT_EQ(TimeBasedGcTrigger::kNeedGc, need_gc);

  EXPECT_NEAR(start + time_to_next_gc, heap.Now(), MsToNs(20));

  // Because allocations have stopped, we should not have needed more than 4 threshold checks.
  EXPECT_LE(threshold_checks, 4);
}

}  // namespace gc
}  // namespace art
