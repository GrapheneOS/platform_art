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

#ifndef ART_RUNTIME_GC_TIME_BASED_GC_TRIGGER_H_
#define ART_RUNTIME_GC_TIME_BASED_GC_TRIGGER_H_

#include <cstddef>
#include <cstdint>

#include "base/atomic.h"
#include "base/macros.h"
#include "base/time_utils.h"

namespace art HIDDEN {
namespace gc {

class TimeBasedGcTrigger {
 public:
  TimeBasedGcTrigger(bool enable_time_based_gc_trigger,
                     double memory_gc_cost_factor,
                     double total_memory_kb = GetTotalMemoryKb());

  bool IsEnabled() const { return enable_time_based_gc_trigger_; }

  // Time based GC trigger doesn't kick in until after the first GC in a
  // process. Use IsActive to check if that's happened yet or not.
  bool IsActive() const { return time_based_gc_threshold_ != 0; }

  // Reset time based GC triggering to the inactive state.
  void Reset(uint64_t now = Now());

  // Call after GC has completed.
  // full: true if the completed GC was a full GC. False if it was young.
  // last_gc_start_time: NanoTime at the start of the GC that completed.
  // native_bytes: Number of GetNativeBytes() currently allocated.
  // gc_cost_ms: milliseconds of GC CPU time taken by the GC.
  void GcCompleted(bool full,
                   uint64_t last_gc_start_time,
                   size_t num_bytes_alive_after_gc,
                   size_t native_bytes,
                   uint64_t gc_cost_ms,
                   uint64_t now = Now());

  // Called when changing the scheduled time of the next threshold check.
  // target_time: the NanoTime for when the threshold check is scheduled.
  // bytes_allocated: The number of bytes currently allocated (or 0), to track
  // whether allocations happen between now and the next check.
  //
  // This should be called with target_time set to
  // std::numeric_limits<uint64_t>::max() after running a threshold check if
  // not otherwise scheduling a new threshold check.
  void ThresholdCheckScheduled(uint64_t target_time, size_t bytes_allocated) {
    next_time_based_gc_threshold_check_ = target_time;
    bytes_allocated_at_last_gc_threshold_check_ = bytes_allocated;
  }

  // Checks whether we should garbage collect:
  enum NeedGc { kNoNeedGc, kNeedGc, kNeedFullGc, kNeedGcThresholdCheck };
  NeedGc ShouldConcurrentGCForJava(size_t new_num_bytes_allocated,
                                   size_t concurrent_start_bytes,
                                   size_t growth_limit,
                                   uint64_t now = Now());

  // Checks the current progress of things based on the passage of time.
  // If kNeedGcThresholdCheck is returned, next_check_target_time will be set
  // to indicate the desired NanoTime of the next threshold check.
  //
  // The caller should call ThresholdCheckScheduled after ThresholdCheck
  // returns to update TimeBasedGcTrigger with the actual scheduled time of
  // the next threshold check, including the case where no new threshold check
  // is scheduled.
  NeedGc ThresholdCheck(size_t bytes_allocated,
                        size_t growth_limit,
                        /*out*/ uint64_t* next_check_target_time,
                        uint64_t now = Now());

  // Return the ratio of the weighted native + java allocated bytes to its target value.
  // A return value > 1.0 means we should collect. Significantly larger values mean we're falling
  // behind.
  float NativeMemoryOverTarget(size_t java_bytes_allocated,
                               size_t current_native_bytes,
                               size_t min_native_bytes_since_last_gc,
                               size_t weighted_num_bytes_allocated,
                               size_t java_gc_start_bytes,
                               /*out*/ bool* prefer_full,
                               uint64_t now = Now());

 private:
  // We want to sample allocation rate periodically to make sure we GC
  // proactively if the allocation rate is on track to breach the growth
  // limit. This function returns true when it's time to do another sample of
  // the allocation rate.
  bool ShouldSampleForGrowthLimit(size_t bytes_allocated, size_t growth_limit) const;

  // Helper class for tracking the area under the curve of memory use over
  // time, used in time based GC triggering.
  class TimeIntegral {
   public:
    TimeIntegral() {}

    // Reset the integral value to zero as of now.
    // This should be called before the first use of TimeIntegral.
    void Reset(uint64_t now);

    // Update the integral for now assuming 'value' is the current value.
    // Returns the updated integral.
    uint64_t AddSample(uint64_t now, uint64_t value);

   private:
    // The total area integrated so far.
    Atomic<uint64_t> integral_;

    // The NanoTime when we last updated the integral value.
    Atomic<uint64_t> time_;

    DISALLOW_COPY_AND_ASSIGN(TimeIntegral);
  };

  const bool enable_time_based_gc_trigger_;

  // How much time_based_gc_threshold_ we get for every 1ms CPU spent doing GC.
  const size_t time_based_gc_threshold_factor_;

  // The time*alloc threshold for when to trigger the next concurrent GC when
  // using time based GC triggering.
  // In units of ms * KB, which should give enough space for a worst case
  // 1 year * 512GB value. When set to 0, falls back to non-time-based GC
  // triggering.
  uint64_t time_based_gc_threshold_ = 0;

  // The NanoTime when we started the most recent GC.
  uint64_t last_gc_start_time_ = 0;

  // The number of bytes that survived the previous GC and previous full GC.
  size_t num_bytes_alive_after_gc_ = 0;
  size_t num_bytes_alive_after_full_gc_ = 0;

  // Approximately the smallest value of GetNativeBytes() we've seen since the last full GC.
  Atomic<size_t> min_native_bytes_since_last_full_gc_;

  // GC stats used in time based GC triggering logic.
  size_t number_of_young_gcs_ = 0;
  uint64_t total_young_cpu_time_ms_ = 0;
  size_t number_of_full_gcs_ = 0;
  uint64_t total_full_cpu_time_ms_ = 0;

  // When time based gc triggering is enabled, we'll do a full GC next if
  // bytes allocated is less than this threshold, otherwise we'll do a young
  // GC.
  size_t gc_type_bytes_allocated_threshold_ = 0;

  // The next GC for native should be young if the number of bytes allocated
  // since the last GC is not less than the number of bytes allocated since
  // last full GC scaled by this factor. This is set in GrowForUtilization and
  // used in NativeMemoryOverTarget to decide whether the next GC for native
  // should be young or full. It is set to 0.0 to indicate the next GC should
  // be young regardless. Otherwise it is the ratio of how much CPU a young GC
  // takes to how much CPU a full GC takes.
  double gc_type_native_bytes_allocated_scale_factor_ = 0.0;

  // The total time*alloc used so far since last GC for Java heap and native
  // heap respectively, in units of ms * KB.
  TimeIntegral time_based_gc_threshold_progress_;
  TimeIntegral time_based_gc_threshold_native_progress_;

  // The NanoTime of the next scheduled time-based gc threshold check.
  uint64_t next_time_based_gc_threshold_check_ = 0;

  size_t bytes_allocated_at_last_gc_threshold_check_ = 0;

  // Time and value of bytes allocated the last time we sampled it for the
  // purposes of predicting when we'll hit the growth limit.
  uint64_t time_of_bytes_allocated_sample_ = 0;
  size_t bytes_allocated_sample_ = 0;

  // How long before hitting growth limit we should trigger GC. Measured in
  // units of milliseconds based on the NanoTime() clock.
  uint64_t gc_trigger_time_before_growth_limit_ms_ = 0;

  // Returns the total memory on device.
  static double GetTotalMemoryKb();

  static uint64_t Now() { return NanoTime(); }

  DISALLOW_COPY_AND_ASSIGN(TimeBasedGcTrigger);
};

}  // namespace gc
}  // namespace art

#endif  // ART_RUNTIME_GC_TIME_BASED_GC_TRIGGER_H_
