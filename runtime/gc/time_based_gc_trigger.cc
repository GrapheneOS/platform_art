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

#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <limits>

#include "android-base/logging.h"
#include "base/globals.h"
#include "base/systrace.h"
#include "base/time_utils.h"
#include "base/utils.h"
#include "com_android_art_rw_flags.h"

namespace art HIDDEN {
namespace gc {

namespace {

// Computes the time_based_gc_threshold_factor used internally for time
// based GC triggering based on the user provided memory_gc_cost_factor
// tuning knob setting.
size_t ComputeTimeBasedGcThresholdFactor(double memory_gc_cost_factor, double total_memory_kb) {
  // memory_gc_cost_factor = (C/T) / (G/M), by definition
  //  where C is the cost of a single GC.
  //        T is the time between GCs.
  //        C / T is fraction of a CPU spent doing GC.
  //        G is memory saved by doing the GC.
  //        M is total memory on device
  //        G / M is fraction of device memory saved doing GC.
  // time_based_gc_threshold = G * T, by definition.
  // time_based_gc_threshold_factor = G * T / C, by definition.
  //
  // Solving for time_based_gc_threshold_factor in terms of
  // memory_gc_cost_factor gives:
  //   G * T / C = M / memory_gc_cost_factor
  if (com::android::art::rw::flags::time_based_gc_triggering_via_integral()) {
    // The time weighted average of Java heap is half the max value for apps
    // that allocate at a constant rate. Adjust the memory_gc_cost_factor
    // accordingly to allow for fair comparison between the two approaches.
    memory_gc_cost_factor *= 2.0;
  }

  return static_cast<size_t>(total_memory_kb / memory_gc_cost_factor);
}

}  // namespace

TimeBasedGcTrigger::TimeBasedGcTrigger(bool enable_time_based_gc_trigger,
                                       double memory_gc_cost_factor,
                                       double total_memory_kb)
    : enable_time_based_gc_trigger_(enable_time_based_gc_trigger),
      time_based_gc_threshold_factor_(
          ComputeTimeBasedGcThresholdFactor(memory_gc_cost_factor, total_memory_kb)),
      min_native_bytes_since_last_full_gc_(0) {}

void TimeBasedGcTrigger::Reset(uint64_t now) {
  time_based_gc_threshold_ = 0;
  if (com::android::art::rw::flags::time_based_gc_triggering_via_integral()) {
    time_based_gc_threshold_progress_.Reset(now);
    time_based_gc_threshold_native_progress_.Reset(now);
  }

  number_of_young_gcs_ = 0;
  total_young_cpu_time_ms_ = 0;
  number_of_full_gcs_ = 0;
  total_full_cpu_time_ms_ = 0;
  bytes_allocated_sample_ = 0;
  time_of_bytes_allocated_sample_ = 0;
  gc_trigger_time_before_growth_limit_ms_ = 0;
}

void TimeBasedGcTrigger::GcCompleted(bool full,
                                     uint64_t last_gc_start_time,
                                     size_t num_bytes_alive_after_gc,
                                     size_t native_bytes,
                                     uint64_t gc_cost_ms,
                                     uint64_t now) {
  last_gc_start_time_ = last_gc_start_time;
  num_bytes_alive_after_gc_ = num_bytes_alive_after_gc;
  if (full || num_bytes_alive_after_gc < num_bytes_alive_after_full_gc_) {
    num_bytes_alive_after_full_gc_ = num_bytes_alive_after_gc;
  }

  if (full) {
    min_native_bytes_since_last_full_gc_.store(native_bytes);
  }

  time_based_gc_threshold_ = time_based_gc_threshold_factor_ * gc_cost_ms;
  if (com::android::art::rw::flags::time_based_gc_triggering_via_integral()) {
    time_based_gc_threshold_progress_.Reset(now);
    time_based_gc_threshold_native_progress_.Reset(now);
  }

  // Track stats for use in deciding when to do young vs. full GC, and for proactive GC triggering.
  if (full) {
    number_of_full_gcs_++;
    total_full_cpu_time_ms_ += gc_cost_ms;
  } else {
    number_of_young_gcs_++;
    total_young_cpu_time_ms_ += gc_cost_ms;
  }

  double young_cpu_time = total_young_cpu_time_ms_ / static_cast<double>(number_of_young_gcs_);
  double full_cpu_time = total_full_cpu_time_ms_ / static_cast<double>(number_of_full_gcs_);
  if (com::android::art::rw::flags::time_based_gc_triggering_generational_heuristics()) {
    // Compute the threshold of bytes allocated needed at time of
    // triggering GC for expected collection throughput of a young GC to
    // exceed the expected throughput of a full GC.
    gc_type_bytes_allocated_threshold_ = 0;

    // Right after a full GC we want to do a young GC. Keep the
    // threshold at 0 in that case. We only need to update the threshold
    // if we just did a young GC.
    gc_type_native_bytes_allocated_scale_factor_ = 0.0;
    if (!full) {
      gc_type_native_bytes_allocated_scale_factor_ = young_cpu_time / full_cpu_time;

      // X: bytes allocated
      // Ny: num bytes alive after last gc
      // Nf: num bytes alive after last full gc
      // Ey: expected young cpu time
      // Ef: expected full cpu time
      //
      // Expected collection throughputs:
      //  young: (X - Ny) / Ey
      //  full:  (X - Nf) / Ef
      //
      // Prefer young GC when young throughput exceeds full throughput:
      //  (X - Ny) / Ey > (X - Nf) / Ef
      //
      // Solving for X beyond which we should prefer young GC:
      //  (X - Ny) / Ey > (X - Nf) / Ef
      //  X * Ef - Ny * Ef > X * Ey - Nf * Ey
      //  X * (Ef - Ey) > Ny * Ef - Nf * Ey
      //  X > (Ny * Ef - Nf * Ey) / (Ef - Ey)
      double threshold = (num_bytes_alive_after_gc_ * full_cpu_time -
                          num_bytes_alive_after_full_gc_ * young_cpu_time) /
                         (full_cpu_time - young_cpu_time);

      if (number_of_full_gcs_ > 0 && young_cpu_time < full_cpu_time && !std::isnan(threshold) &&
          threshold > 0.0 && threshold < std::numeric_limits<size_t>::max()) {
        gc_type_bytes_allocated_threshold_ = static_cast<size_t>(threshold);
      } else {
        // If full GC is faster than young, we'll just use full.
        gc_type_bytes_allocated_threshold_ = std::numeric_limits<size_t>::max();
      }
    }
  }

  // Estimate how long before hitting growth limit we should trigger GC.
  // This is difficult for a number of reasons including:
  // * GC time depends on CPU frequency, CPU core, and system load.
  // * Young GC might fail to reclaim enough depending on floating garbage.
  // * We don't have to wait for a full GC to free memory in case of CMC.
  // Local testing suggests basing our estimate on average GC time is more
  // effective than using the most recent GC time. Until we get better
  // insights to the contrary, we will estimate the required NanoTime() time
  // to be the worst case of average young, average full, and most recent GC
  // thread CPU time.
  double slack = gc_cost_ms;
  if (number_of_young_gcs_ > 0) {
    slack = std::max(slack, young_cpu_time);
  }
  if (number_of_full_gcs_ > 0) {
    slack = std::max(slack, full_cpu_time);
  }
  gc_trigger_time_before_growth_limit_ms_ = slack;

  bytes_allocated_sample_ = num_bytes_alive_after_gc;
  time_of_bytes_allocated_sample_ = last_gc_start_time;
}

TimeBasedGcTrigger::NeedGc TimeBasedGcTrigger::ShouldConcurrentGCForJava(
    size_t new_num_bytes_allocated,
    size_t concurrent_start_bytes,
    size_t growth_limit,
    uint64_t now) {
  if (com::android::art::rw::flags::enable_time_based_gc_triggering()) {
    if (IsActive()) {
      NeedGc need_gc = kNeedGc;
      if (new_num_bytes_allocated < gc_type_bytes_allocated_threshold_) {
        need_gc = kNeedFullGc;
      }

      if (new_num_bytes_allocated >= concurrent_start_bytes) {
        // Time based gc triggering sets concurrent_start_bytes_ for use as a
        // last resort to ensure we start GC before running out of heap
        // entirely.
        return need_gc;
      }

      uint64_t time_since_last_gc_ms = NsToMs(now - last_gc_start_time_);

      size_t bytes_allocated_since_last_gc_kb =
          (new_num_bytes_allocated - num_bytes_alive_after_gc_) / KB;
      uint64_t threshold_progress;
      if (com::android::art::rw::flags::time_based_gc_triggering_via_integral()) {
        threshold_progress =
            time_based_gc_threshold_progress_.AddSample(now, bytes_allocated_since_last_gc_kb);
      } else {
        threshold_progress = bytes_allocated_since_last_gc_kb * time_since_last_gc_ms;
      }

      if (new_num_bytes_allocated < gc_type_bytes_allocated_threshold_) {
        threshold_progress += time_since_last_gc_ms *
                              ((num_bytes_alive_after_gc_ - num_bytes_alive_after_full_gc_) / KB);
      }

      if (threshold_progress >= time_based_gc_threshold_) {
        return need_gc;
      }

      if (bytes_allocated_since_last_gc_kb > 0) {
        // If the app stops allocating, GC will need to be triggered by the
        // passage of time. Compute the time at which GC should be triggered
        // in that case. We need to explicitly request a time-based GC
        // threshold check if there isn't already one scheduled to run before
        // then.
        uint64_t gc_trigger_time;
        if (com::android::art::rw::flags::time_based_gc_triggering_via_integral()) {
          uint64_t time_delta_ms =
              (time_based_gc_threshold_ - threshold_progress) / bytes_allocated_since_last_gc_kb;
          gc_trigger_time = now + MsToNs(time_delta_ms);
        } else {
          uint64_t time_delta_ms = time_based_gc_threshold_ / bytes_allocated_since_last_gc_kb;
          gc_trigger_time = last_gc_start_time_ + MsToNs(time_delta_ms);
        }
        if (gc_trigger_time < next_time_based_gc_threshold_check_) {
          return kNeedGcThresholdCheck;
        }
      }

      if (ShouldSampleForGrowthLimit(new_num_bytes_allocated, growth_limit)) {
        return kNeedGcThresholdCheck;
      }

      return kNoNeedGc;
    }
  }

  // For a Java allocation, we only check whether the number of Java allocated bytes excceeds a
  // threshold. By not considering native allocation here, we (a) ensure that Java heap bounds are
  // maintained, and (b) reduce the cost of the check here.
  return new_num_bytes_allocated >= concurrent_start_bytes ? kNeedGc : kNoNeedGc;
}

TimeBasedGcTrigger::NeedGc TimeBasedGcTrigger::ThresholdCheck(
    size_t bytes_allocated,
    size_t growth_limit,
    /*out*/ uint64_t* next_check_target_time,
    uint64_t now) {
  if (!IsActive()) {
    // Time based GC triggering isn't currently active. Nothing to do here.
    return kNoNeedGc;
  }

  // Check if we need to proactively trigger GC to avoid unnecessary blocking
  // GC if we are on track to hit the growth limit.
  if (ShouldSampleForGrowthLimit(bytes_allocated, growth_limit)) {
    double time_since_last_sample_ms = NsToMs(now - time_of_bytes_allocated_sample_);
    double bytes_since_last_sample = UnsignedDifference(bytes_allocated, bytes_allocated_sample_);
    double bytes_per_ms = bytes_since_last_sample / time_since_last_sample_ms;

    double time_to_growth_limit_ms =
        UnsignedDifference(growth_limit, bytes_allocated) / bytes_per_ms;
    double time_to_next_check_ms = time_to_growth_limit_ms / 4.0;
    if (time_to_growth_limit_ms - time_to_next_check_ms < gc_trigger_time_before_growth_limit_ms_) {
      ScopedTrace trace("ProactiveGcRequested");
      return bytes_allocated < gc_type_bytes_allocated_threshold_ ? kNeedFullGc : kNeedGc;
    }
  }

  size_t bytes_allocated_since_last_gc_kb = (bytes_allocated - num_bytes_alive_after_gc_) / KB;
  uint64_t time_since_last_gc_ms = NsToMs(now - last_gc_start_time_);

  uint64_t threshold_progress;
  if (com::android::art::rw::flags::time_based_gc_triggering_via_integral()) {
    threshold_progress =
        time_based_gc_threshold_progress_.AddSample(now, bytes_allocated_since_last_gc_kb);
  } else {
    threshold_progress = bytes_allocated_since_last_gc_kb * time_since_last_gc_ms;
  }

  NeedGc need_gc = kNeedGc;
  if (bytes_allocated < gc_type_bytes_allocated_threshold_) {
    need_gc = kNeedFullGc;
    threshold_progress +=
        time_since_last_gc_ms * ((num_bytes_alive_after_gc_ - num_bytes_alive_after_full_gc_) / KB);
  }

  if (threshold_progress >= time_based_gc_threshold_) {
    ScopedTrace trace("PureTimeGcRequested");
    return need_gc;
  }

  if (bytes_allocated_since_last_gc_kb == 0) {
    // The timeout threshold will not be reached until another allocation
    // takes place.
    return kNoNeedGc;
  }

  uint64_t time_delta_ms;
  if (com::android::art::rw::flags::time_based_gc_triggering_via_integral()) {
    time_delta_ms = time_since_last_gc_ms + (time_based_gc_threshold_ - threshold_progress) /
                                                bytes_allocated_since_last_gc_kb;
  } else {
    time_delta_ms = time_based_gc_threshold_ / bytes_allocated_since_last_gc_kb;
  }

  if (bytes_allocated > bytes_allocated_at_last_gc_threshold_check_) {
    // There have been allocations since the last check, which suggests the
    // application is actively allocating objects. Schedule the next check
    // earlier than we would otherwise to avoid having to reschedule the task
    // on every allocation.
    //
    // Say T time has passed and B bytes have been allocated since the last
    // GC and our threshold is M. If we keep allocating at the same rate,
    // we'll reach the threshold when K*T time has passed and K*B bytes have
    // been allocated for some value K. Schedule the next check for time K*T.
    //
    //   (K*T) * (K*B) = M
    //   K = sqrt(M/(T*B))
    //   K*T = sqrt(T*M/B)
    //
    // Where T is time_since_last_gc_ms and M/B is what we calculated for the
    // original time_delta_ms value.
    time_delta_ms = static_cast<uint64_t>(std::sqrt(time_since_last_gc_ms * time_delta_ms));
  }
  uint64_t target_time = last_gc_start_time_ + MsToNs(time_delta_ms);

  // Throttle threshold checks to avoid spamming them. Being within 10ms of
  // the pure time trigger is plenty good.
  *next_check_target_time = std::max(target_time, now + MsToNs(10));

  if (ShouldSampleForGrowthLimit(bytes_allocated, growth_limit)) {
    bytes_allocated_sample_ = bytes_allocated;
    time_of_bytes_allocated_sample_ = now;
  }

  return kNeedGcThresholdCheck;
}

float TimeBasedGcTrigger::NativeMemoryOverTarget(size_t java_bytes_allocated,
                                                 size_t current_native_bytes,
                                                 size_t min_native_bytes_since_last_gc,
                                                 size_t weighted_num_bytes_allocated,
                                                 size_t java_gc_start_bytes,
                                                 /*out*/ bool* prefer_full,
                                                 uint64_t now) {
  CHECK(min_native_bytes_since_last_gc <= current_native_bytes);

  size_t min_native_bytes_since_last_full_gc =
      min_native_bytes_since_last_full_gc_.load(std::memory_order_relaxed);
  if (min_native_bytes_since_last_full_gc > min_native_bytes_since_last_gc) {
    min_native_bytes_since_last_full_gc_.store(min_native_bytes_since_last_gc,
                                               std::memory_order_relaxed);
  }

  size_t new_native_bytes =
      UnsignedDifference(current_native_bytes, min_native_bytes_since_last_gc);

  if (weighted_num_bytes_allocated >= java_gc_start_bytes) {
    // Time based gc triggering sets java_gc_start_bytes for use as a
    // last resort to ensure we start GC before running out of heap
    // entirely.
    return static_cast<float>(weighted_num_bytes_allocated) /
           static_cast<float>(java_gc_start_bytes);
  }

  uint64_t time_since_last_gc_ms = NsToMs(now - last_gc_start_time_);
  uint64_t threshold_progress;
  if (com::android::art::rw::flags::time_based_gc_triggering_via_integral()) {
    size_t bytes_allocated_since_last_gc_kb =
        (java_bytes_allocated - num_bytes_alive_after_gc_) / KB;
    threshold_progress =
        time_based_gc_threshold_progress_.AddSample(now, bytes_allocated_since_last_gc_kb);
    threshold_progress +=
        time_based_gc_threshold_native_progress_.AddSample(now, new_native_bytes / KB);
  } else {
    size_t new_num_bytes_allocated = java_bytes_allocated + new_native_bytes;
    size_t bytes_allocated_since_last_gc_kb =
        (new_num_bytes_allocated - num_bytes_alive_after_gc_) / KB;
    threshold_progress = bytes_allocated_since_last_gc_kb * time_since_last_gc_ms;
  }

  if (com::android::art::rw::flags::time_based_gc_triggering_generational_heuristics()) {
    size_t growth_since_last_gc =
        UnsignedDifference(java_bytes_allocated + current_native_bytes,
                           num_bytes_alive_after_gc_ + min_native_bytes_since_last_gc);
    size_t growth_since_last_full_gc =
        UnsignedDifference(java_bytes_allocated + current_native_bytes,
                           num_bytes_alive_after_full_gc_ + min_native_bytes_since_last_full_gc);

    if (growth_since_last_gc >=
        growth_since_last_full_gc * gc_type_native_bytes_allocated_scale_factor_) {
      *prefer_full = false;
    } else {
      *prefer_full = true;
      threshold_progress +=
          time_since_last_gc_ms *
          (UnsignedDifference(growth_since_last_full_gc, growth_since_last_gc) / KB);
    }
  }

  return static_cast<float>(threshold_progress) / static_cast<float>(time_based_gc_threshold_);
}

bool TimeBasedGcTrigger::ShouldSampleForGrowthLimit(size_t bytes_allocated,
                                                    size_t growth_limit) const {
  // We sample after allocating 25% of the way towards the growth limit since
  // the previous sample. That should give enough time between samples to get
  // a decent estimate of allocation rate, but also give us enough time to
  // trigger GC before we hit the growth limit.
  return UnsignedDifference(bytes_allocated, bytes_allocated_sample_) >
         UnsignedDifference(growth_limit, bytes_allocated_sample_) / 4;
}

void TimeBasedGcTrigger::TimeIntegral::Reset(uint64_t now) {
  integral_.store(0);
  time_.store(now);
}

uint64_t TimeBasedGcTrigger::TimeIntegral::AddSample(uint64_t now, uint64_t value) {
  uint64_t before = time_.load(std::memory_order_relaxed);
  uint64_t time_delta_ms = NsToMs(now - before);
  if (time_delta_ms > 0 && time_.compare_exchange_weak(before, now, std::memory_order_relaxed)) {
    uint64_t integral_delta = time_delta_ms * value;
    return integral_.fetch_add(integral_delta, std::memory_order_relaxed) + integral_delta;
  }
  return integral_.load(std::memory_order_relaxed);
}

double TimeBasedGcTrigger::GetTotalMemoryKb() {
  double num_pages = static_cast<double>(sysconf(_SC_PHYS_PAGES));
  double page_size = static_cast<double>(sysconf(_SC_PAGESIZE));
  return num_pages * page_size / KB;
}

}  // namespace gc
}  // namespace art
