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

#include "stl_util.h"

#include <memory>

#include "gtest/gtest.h"

namespace art {

// The iterator yields an lvalue reference. `ZipCount` should work even if
// the container contains a non-copyable type, like unique_ptr.
TEST(StlUtilTest, ZipCountLvalueRef) {
  std::vector<std::unique_ptr<std::string>> container;
  container.push_back(std::make_unique<std::string>("a"));
  container.push_back(std::make_unique<std::string>("b"));
  container.push_back(std::make_unique<std::string>("c"));

  std::string result;
  for (auto&& [value, index] : ZipCount(container)) {
    static_assert(std::is_same_v<decltype(value), std::unique_ptr<std::string>&>);
    static_assert(std::is_same_v<decltype(index), size_t>);
    result += *value;
    result += std::to_string(index);
  }
  EXPECT_EQ(result, "a0b1c2");
}

// The iterator yields a const lvalue reference. `ZipCount` should work even if
// the container contains a non-copyable type, like unique_ptr.
TEST(StlUtilTest, ZipCountConstLvalueRef) {
  auto cmp = [](const std::unique_ptr<std::string>& a, const std::unique_ptr<std::string>& b) {
    return *a < *b;
  };
  std::set<std::unique_ptr<std::string>, decltype(cmp)> container(cmp);
  container.insert(std::make_unique<std::string>("a"));
  container.insert(std::make_unique<std::string>("b"));
  container.insert(std::make_unique<std::string>("c"));

  std::string result;
  for (auto&& [value, index] : ZipCount(container)) {
    static_assert(std::is_same_v<decltype(value), const std::unique_ptr<std::string>&>);
    static_assert(std::is_same_v<decltype(index), size_t>);
    result += *value;
    result += std::to_string(index);
  }
  EXPECT_EQ(result, "a0b1c2");
}

// The iterator yields a prvalue.
TEST(StlUtilTest, ZipCountPrvalue) {
  IterationRange<SplitStringIter> range = SplitString("a,b,c", ',');

  std::string result;
  for (auto&& [value, index] : ZipCount(range)) {
    static_assert(std::is_same_v<decltype(value), std::string_view>);
    static_assert(std::is_same_v<decltype(index), size_t>);
    result += value;
    result += std::to_string(index);
  }
  EXPECT_EQ(result, "a0b1c2");
}

}  // namespace art
