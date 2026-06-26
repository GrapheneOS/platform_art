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

#ifndef ART_LIBARTBASE_BASE_LOCK_FREE_HASH_TABLE_H_
#define ART_LIBARTBASE_BASE_LOCK_FREE_HASH_TABLE_H_

#include <atomic>
#include <optional>
#include <utility>

#include "base/atomic.h"
#include "base/bit_utils.h"
#include "base/macros.h"

namespace art {

// Generic lock-free hash table for storing key-value pairs.
// Template arguments K and V must be trivially copyable and fit in atomic types.
//
// All operations other than GrowTable and Swap can safely be called concurrently.
//
// We guarantee that a new key insertion happens-before an operation that observes its existence
// in the table. If client updates of values use memory_order::release (or memory_order::seq_cst),
// then the same holds for values.
//
// Note: Currently this implementation does not automatically grow the table.
// The caller or derived class must handle table growth if needed (e.g., when
// the table becomes full).
template <typename K,
          typename V,
          K kEmptyKey = K(),
          V kEmptyValue = V(),
          typename HashFn = std::hash<K>>
class LockFreeHashTable {
 public:
  struct Entry {
    Entry() : key(kEmptyKey), value(kEmptyValue) {}
    std::atomic<K> key;
    std::atomic<V> value;
  };

  static_assert(std::atomic<K>::is_always_lock_free);
  static_assert(std::atomic<V>::is_always_lock_free);
  static_assert(sizeof(K) <= sizeof(uintptr_t));
  static_assert(sizeof(V) <= sizeof(uintptr_t));
  static_assert(sizeof(K) == alignof(K));
  static_assert(sizeof(V) == alignof(V));

  inline explicit LockFreeHashTable(size_t initial_size)
      : capacity_(initial_size), element_count_(0) {
    DCHECK(IsPowerOfTwo(capacity_));
    table_ = new Entry[capacity_];
  }

  virtual ~LockFreeHashTable() { delete[] table_; }

  // Returns the pointer to the value corresponding to the key if one exists.
  // Returns nullptr otherwise.
  inline std::atomic<V>* Find(K key) const {
    DCHECK_NE(key, kEmptyKey);
    size_t hash = Hash(key);
    for (size_t i = 0; i < capacity_; ++i) {
      size_t index = (hash + i) & (capacity_ - 1);
      K entry_key = table_[index].key.load(std::memory_order_acquire);
      if (LIKELY(entry_key == key)) {
        return &table_[index].value;
      }
      if (entry_key == kEmptyKey) {
        return nullptr;
      }
    }
    return nullptr;
  }

  // Returns the value corresponding to the key if one exists. Returns kEmptyValue otherwise.
  V Get(K key) const {
    std::atomic<V>* val = Find(key);
    if (val != nullptr) {
      return val->load(std::memory_order_acquire);
    }
    return kEmptyValue;
  }

  // Creates a key-value entry in the table and returns the pointer to the value.
  // If the key already exists, returns the pointer to the existing value.
  // Returns nullptr if the table is full.
  inline std::atomic<V>* Insert(K key) {
    DCHECK_NE(key, kEmptyKey);
    size_t hash = Hash(key);

    for (size_t i = 0; i < capacity_; ++i) {
      size_t index = (hash + i) & (capacity_ - 1);
      K entry_key = table_[index].key.load(std::memory_order_acquire);

      if (entry_key == kEmptyKey) {
        if (table_[index].key.compare_exchange_strong(entry_key, key, std::memory_order_acq_rel)) {
          element_count_.fetch_add(1, std::memory_order_release);
          return &table_[index].value;
        }

        // CAS failed, entry_key has the newly inserted key. Fallback to check if that is the
        // key we want to insert.
      }

      if (entry_key == key) {
        return &table_[index].value;
      }
    }
    return nullptr;
  }

  // Grows the table to the new_capacity and rehashes all the entries in the
  // old table into the new table. This is expected to be called when there are
  // no concurrent accesses to the table. It is recommended that the users use
  // reader-writer lock to ensure mutual exclusion when calling the GrowTable.
  inline void GrowTable(size_t new_capacity) {
    DCHECK(IsPowerOfTwo(new_capacity));
    DCHECK_GT(new_capacity, capacity_);
    Entry* old_table = table_;
    table_ = nullptr;
    Entry* new_table = new Entry[new_capacity];

    for (size_t i = 0; i < capacity_; ++i) {
      K key = old_table[i].key.load(std::memory_order_relaxed);
      if (key == kEmptyKey) {
        continue;
      }

      // We directly use relaxed loads and stores since there are no concurrent accesses here.
      // We don't need stronger guarantee provided by Insert here.
      V value = old_table[i].value.load(std::memory_order_relaxed);
      size_t hash = Hash(key);
      for (size_t j = 0;; ++j) {
        DCHECK_LT(j, new_capacity);
        size_t index = (hash + j) & (new_capacity - 1);
        if (new_table[index].key.load(std::memory_order_relaxed) == kEmptyKey) {
          new_table[index].key.store(key, std::memory_order_relaxed);
          new_table[index].value.store(value, std::memory_order_relaxed);
          break;
        }
      }
    }

    delete[] old_table;
    table_ = new_table;
    capacity_ = new_capacity;
  }

  // Returns the approximate number of elements in the table. It is a lower bound on the element
  // count and can be off by up to the number of active threads.
  size_t Size(std::memory_order order = std::memory_order_seq_cst) const {
    return element_count_.load(order);
  }

  size_t Capacity() const { return capacity_; }

  // This is expected to be called only when there are no threads accessing the hash table.
  void Swap(LockFreeHashTable& other) {
    std::swap(table_, other.table_);
    std::swap(capacity_, other.capacity_);

    // std::atomic is not swappable, so we do it manually.
    size_t tmp_count = element_count_.load(std::memory_order_relaxed);
    element_count_.store(other.element_count_.load(std::memory_order_relaxed),
                         std::memory_order_relaxed);
    other.element_count_.store(tmp_count, std::memory_order_relaxed);
  }

 protected:
  size_t Hash(K key) const { return HashFn()(key); }

  size_t capacity_;
  std::atomic<size_t> element_count_;
  Entry* table_;
};

}  // namespace art

#endif  // ART_LIBARTBASE_BASE_LOCK_FREE_HASH_TABLE_H_
