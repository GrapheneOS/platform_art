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

#include "lock_free_hash_table.h"

#include <gtest/gtest.h>

#include <thread>
#include <vector>

namespace art {

template <typename K, typename V, K kEmptyKey, V kEmptyValue>
std::pair<std::atomic<V>*, bool> Insert(LockFreeHashTable<K, V, kEmptyKey, kEmptyValue>& table,
                                        K key,
                                        V value) {
  auto val_ptr = table.Insert(key);
  if (val_ptr != nullptr) {
    V expected = kEmptyValue;
    bool success = val_ptr->compare_exchange_strong(expected, value, std::memory_order_acq_rel);
    return {val_ptr, success};
  }
  return {val_ptr, false};
}

class LockFreeHashTableTest : public ::testing::Test {};

TEST_F(LockFreeHashTableTest, SmokeTest) {
  LockFreeHashTable<uint32_t, uint32_t, 0, 0> table(16);

  EXPECT_EQ(table.Size(), 0u);
  EXPECT_EQ(table.Capacity(), 16u);

  // Insert
  auto [val_ptr, inserted] = Insert(table, 1u, 10u);
  EXPECT_TRUE(inserted);
  ASSERT_NE(val_ptr, nullptr);
  EXPECT_EQ(val_ptr->load(), 10u);
  EXPECT_EQ(table.Size(), 1u);

  // Insert duplicate
  auto [val_ptr2, inserted2] = Insert(table, 1u, 20u);
  EXPECT_FALSE(inserted2);
  EXPECT_EQ(val_ptr2, val_ptr);
  EXPECT_EQ(val_ptr2->load(), 10u);
  EXPECT_EQ(table.Size(), 1u);

  // Find
  std::atomic<uint32_t>* found_ptr = table.Find(1u);
  EXPECT_EQ(found_ptr, val_ptr);

  // Find non-existent
  EXPECT_EQ(table.Find(2u), nullptr);

  // Get
  EXPECT_EQ(table.Get(1u), 10u);
  EXPECT_EQ(table.Get(2u), 0u);

  // Update via pointer
  val_ptr->store(15u, std::memory_order_release);
  EXPECT_EQ(table.Get(1u), 15u);
}

TEST_F(LockFreeHashTableTest, ConcurrentInsertAndRead) {
  static constexpr size_t kNumThreads = 4;
  static constexpr size_t kItemsPerThread = 1024;
  static constexpr size_t kCapacity = kNumThreads * kItemsPerThread * 2;  // Overprovision capacity

  LockFreeHashTable<uint32_t, uint32_t, 0, 0> table(kCapacity);

  auto thread_func = [&](uint32_t thread_id) {
    uint32_t start_key = thread_id * kItemsPerThread + 1;
    uint32_t end_key = start_key + kItemsPerThread;

    // Phase 1: Concurrent Insertion
    for (uint32_t key = start_key; key < end_key; ++key) {
      uint32_t value = key + 1000;
      auto [val_ptr, inserted] = Insert(table, key, value);
      ASSERT_TRUE(inserted) << "Thread " << thread_id << " failed to insert key " << key;
      ASSERT_NE(val_ptr, nullptr);
      EXPECT_EQ(val_ptr->load(), value);
    }

    // Phase 2: Repeated Concurrent Reads
    for (int i = 0; i < 100; ++i) {  // Repeat reads to catch race issues
      for (uint32_t key = start_key; key < end_key; ++key) {
        uint32_t expected_value = key + 1000;
        uint32_t found_value = table.Get(key);
        EXPECT_EQ(found_value, expected_value)
            << "Thread " << thread_id << " read incorrect value for key " << key << " on iteration "
            << i;
      }
    }
  };

  std::vector<std::thread> threads;
  for (uint32_t i = 0; i < kNumThreads; ++i) {
    threads.emplace_back(thread_func, i);
  }

  for (auto& t : threads) {
    t.join();
  }

  EXPECT_EQ(table.Size(), kNumThreads * kItemsPerThread);

  // Final check of all values from the main thread
  for (uint32_t key = 1; key <= kNumThreads * kItemsPerThread; ++key) {
    uint32_t expected_value = key + 1000;
    EXPECT_EQ(table.Get(key), expected_value) << "Final check failed for key " << key;
  }
}

TEST_F(LockFreeHashTableTest, DuplicateInsertAndRead) {
  static constexpr size_t kNumThreads = 4;
  static constexpr size_t kNumItems = 1024;
  static constexpr size_t kCapacity = kNumItems * 2;  // Overprovision capacity

  LockFreeHashTable<uint32_t, uint32_t, 0, 0> table(kCapacity);

  auto thread_func = [&](uint32_t thread_id) {
    uint32_t start_key = 1;
    uint32_t end_key = kNumItems + start_key;

    // Phase 1: Duplicate Insertion. All threads try to insert the same set of keys.
    for (uint32_t key = start_key; key < end_key; ++key) {
      uint32_t value = key + 1000;
      auto [val_ptr, inserted] = Insert(table, key, value);
      ASSERT_NE(val_ptr, nullptr);
      EXPECT_EQ(val_ptr->load(), value);
    }

    // Phase 2: Repeated Concurrent Reads
    for (int i = 0; i < 100; ++i) {  // Repeat reads to catch race issues
      for (uint32_t key = start_key; key < end_key; ++key) {
        uint32_t expected_value = key + 1000;
        uint32_t found_value = table.Get(key);
        EXPECT_EQ(found_value, expected_value)
            << "Thread " << thread_id << " read incorrect value for key " << key << " on iteration "
            << i;
      }
    }
  };

  std::vector<std::thread> threads;
  for (uint32_t i = 0; i < kNumThreads; ++i) {
    threads.emplace_back(thread_func, i);
  }

  for (auto& t : threads) {
    t.join();
  }

  EXPECT_EQ(table.Size(), kNumItems);

  // Final check of all values from the main thread
  for (uint32_t key = 1; key <= kNumItems; ++key) {
    uint32_t expected_value = key + 1000;
    EXPECT_EQ(table.Get(key), expected_value) << "Final check failed for key " << key;
  }
}

}  // namespace art
