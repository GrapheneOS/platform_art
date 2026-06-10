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

#ifndef ART_LIBARTBASE_BASE_INLINED_STACK_H_
#define ART_LIBARTBASE_BASE_INLINED_STACK_H_

#include <vector>

namespace art HIDDEN {

// Helper class for a stack with inline storage for up to `kMaxStackEntries` elements,
// extended by heap-allocated `std::vector<>` if `kMaxStackEntries` is exceeded.
template <typename T, size_t kMaxStackEntries>
class InlinedStack {
 public:
  void push(const T& value) {
    if (LIKELY(size_ < kMaxStackEntries)) {
      inlined_entries_[size_] = value;
    } else {
      heap_entries_.push_back(value);
    }
    ++size_;
  }

  T pop() {
    DCHECK_GT(size_, 0);
    --size_;
    if (LIKELY(size_ < kMaxStackEntries)) {
      return inlined_entries_[size_];
    } else {
      DCHECK(!heap_entries_.empty());
      T value = heap_entries_.back();
      heap_entries_.pop_back();
      return value;
    }
  }

  size_t size() const { return size_; }
  bool empty() const { return size_ == 0; };

 private:
  T inlined_entries_[kMaxStackEntries];
  std::vector<T> heap_entries_;
  size_t size_ = 0;
};

}  // namespace art

#endif  // ART_LIBARTBASE_BASE_INLINED_STACK_H_
