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

#include "secure_compilation.h"

#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <memory>
#include <string>
#include <vector>

#include "android-base/result-gmock.h"
#include "file_utils.h"

namespace art {
namespace artd {
namespace {

using ::android::base::Result;
using ::android::base::testing::Ok;
using ::testing::_;
using ::testing::ElementsAre;
using ::testing::InSequence;
using ::testing::Not;
using ::testing::Return;

class TestVerificationCmdlineBuilder : public VerificationCmdlineBuilder {
 public:
  using VerificationCmdlineBuilder::DoAddArgs;
};

class MockSecureVerificationContext : public compos::SecureVerificationContextInterface {
 public:
  MOCK_METHOD(android::base::Result<void>,
              AddExactMatchRule,
              (std::string_view format_string, const std::vector<int>& fds),
              (override));
  MOCK_METHOD(android::base::Result<void>,
              AddDisallowedArgumentRule,
              (std::string_view compiler_arg, bool is_prefix),
              (override));
  MOCK_METHOD(android::base::Result<void>,
              AddIgnoredArgumentRule,
              (std::string_view compiler_arg, bool is_prefix),
              (override));
  MOCK_METHOD(android::base::Result<void>,
              CombineWithPreviousMatchRule,
              (std::string_view compiler_arg, bool is_prefix),
              (override));
  MOCK_METHOD(android::base::Result<void>, Verify, (std::string_view manifest_path), (override));
};

class VerificationCmdlineBuilderTest : public ::testing::Test {
 protected:
  void SetUp() override {
    mock_context_ = std::make_unique<MockSecureVerificationContext>();
    EXPECT_CALL(*mock_context_, AddDisallowedArgumentRule(_, _))
        .WillRepeatedly(Return(Result<void>()));
    EXPECT_CALL(*mock_context_, AddIgnoredArgumentRule(_, _))
        .WillRepeatedly(Return(Result<void>()));
    EXPECT_CALL(*mock_context_, CombineWithPreviousMatchRule(_, _))
        .WillRepeatedly(Return(Result<void>()));
  }

  std::unique_ptr<MockSecureVerificationContext> mock_context_;
};

TEST_F(VerificationCmdlineBuilderTest, AddExactMatchRule) {
  EXPECT_CALL(*mock_context_, AddExactMatchRule("arg1", ElementsAre()))
      .WillOnce(Return(Result<void>()));
  EXPECT_CALL(*mock_context_, AddExactMatchRule("arg2=!,!", ElementsAre(1, 2)))
      .WillOnce(Return(Result<void>()));

  VerificationCmdlineBuilder builder;
  builder.Add("arg1");
  builder.AddFds("arg2=%D", {1, 2}, ",");
  EXPECT_THAT(builder.AddVerificationRules(mock_context_.get()), Ok());
}

TEST_F(VerificationCmdlineBuilderTest, AddExactMatchRuleForRuntimeArgs) {
  EXPECT_CALL(*mock_context_, AddExactMatchRule("--runtime-arg", ElementsAre()))
      .Times(5)
      .WillRepeatedly(Return(Result<void>()));
  EXPECT_CALL(*mock_context_, AddExactMatchRule("other-arg", ElementsAre()))
      .WillOnce(Return(Result<void>()));

  EXPECT_CALL(*mock_context_, AddExactMatchRule("-Xbootclasspathfds:!", ElementsAre(1)))
      .WillOnce(Return(Result<void>()));
  EXPECT_CALL(*mock_context_, AddExactMatchRule("-Xbootclasspathvdexfds:!", ElementsAre(2)))
      .WillOnce(Return(Result<void>()));
  EXPECT_CALL(*mock_context_, AddExactMatchRule("-Xbootclasspathimagefds:!", ElementsAre(3)))
      .WillOnce(Return(Result<void>()));
  EXPECT_CALL(*mock_context_, AddExactMatchRule("-Xbootclasspathoatfds:!", ElementsAre(4)))
      .WillOnce(Return(Result<void>()));
  EXPECT_CALL(*mock_context_, AddExactMatchRule("-Xtarget-sdk-version:30", ElementsAre()))
      .WillOnce(Return(Result<void>()));

  // -verbose:oat should be ignored
  EXPECT_CALL(*mock_context_, AddIgnoredArgumentRule("--runtime-arg", false))
      .WillOnce(Return(Result<void>()));
  EXPECT_CALL(*mock_context_, CombineWithPreviousMatchRule("-verbose:", true))
      .WillOnce(Return(Result<void>()));

  VerificationCmdlineBuilder builder;
  builder.AddRuntimeFds("-Xbootclasspathfds:%D", {1}, ":");
  builder.AddRuntimeFds("-Xbootclasspathvdexfds:%D", {2}, ":");
  builder.AddRuntimeFds("-Xbootclasspathimagefds:%D", {3}, ":");
  builder.AddRuntimeFds("-Xbootclasspathoatfds:%D", {4}, ":");
  builder.AddRuntime("-Xtarget-sdk-version:30");
  builder.AddRuntime("-verbose:oat");
  builder.Add("other-arg");

  EXPECT_THAT(builder.AddVerificationRules(mock_context_.get()), Ok());
}

TEST_F(VerificationCmdlineBuilderTest, AddIgnoredArgumentRule) {
  auto mock_context = std::make_unique<MockSecureVerificationContext>();
  EXPECT_CALL(*mock_context, AddIgnoredArgumentRule("--swap-fd=", true))
      .WillOnce(Return(Result<void>()));
  EXPECT_CALL(*mock_context, AddIgnoredArgumentRule("--compiler-filter=", true))
      .WillOnce(Return(Result<void>()));
  EXPECT_CALL(*mock_context, AddIgnoredArgumentRule("--compilation-reason=", true))
      .WillOnce(Return(Result<void>()));
  EXPECT_CALL(*mock_context, AddIgnoredArgumentRule("--cpu-set=", true))
      .WillOnce(Return(Result<void>()));
  EXPECT_CALL(*mock_context, AddIgnoredArgumentRule("-j", true)).WillOnce(Return(Result<void>()));
  EXPECT_CALL(*mock_context, AddIgnoredArgumentRule("--comments=", true))
      .WillOnce(Return(Result<void>()));
  EXPECT_CALL(*mock_context, AddIgnoredArgumentRule("--dm-fd=", true))
      .WillOnce(Return(Result<void>()));
  EXPECT_CALL(*mock_context, AddIgnoredArgumentRule("--profile-file-fd=", true))
      .WillOnce(Return(Result<void>()));
  EXPECT_CALL(*mock_context, AddIgnoredArgumentRule("--app-image-optional", true))
      .WillOnce(Return(Result<void>()));
  EXPECT_CALL(*mock_context, AddIgnoredArgumentRule("--runtime-arg", false))
      .WillOnce(Return(Result<void>()));
  EXPECT_CALL(*mock_context, CombineWithPreviousMatchRule("-verbose:", true))
      .WillOnce(Return(Result<void>()));
  EXPECT_CALL(*mock_context, AddDisallowedArgumentRule("--input-vdex-fd=", true))
      .WillOnce(Return(Result<void>()));
  EXPECT_CALL(*mock_context, AddExactMatchRule("--image-format=lz4", ElementsAre()))
      .WillOnce(Return(Result<void>()));

  VerificationCmdlineBuilder builder;
  builder.AddFd("--swap-fd=%D", 1);
  builder.AddFd("--input-vdex-fd=%D", 2);
  builder.AddFd("--dm-fd=%D", 3);
  builder.AddFd("--profile-file-fd=%D", 4);
  builder.Add("--image-format=lz4");
  builder.Add("--compiler-filter=verify");
  builder.Add("--compilation-reason=verify");
  builder.Add("--cpu-set=0-4");
  builder.Add("-j5");
  builder.Add("--app-image-optional");
  builder.Add("--comments=test");
  EXPECT_THAT(builder.AddVerificationRules(mock_context.get()), Ok());
}

TEST_F(VerificationCmdlineBuilderTest, FormatFdArg) {
  EXPECT_CALL(*mock_context_, AddExactMatchRule("arg=!", ElementsAre(1)))
      .WillOnce(Return(Result<void>()));
  EXPECT_CALL(*mock_context_, AddExactMatchRule("arg2=!:!", ElementsAre(2, 3)))
      .WillOnce(Return(Result<void>()));

  VerificationCmdlineBuilder builder;
  builder.AddFd("arg=%D", 1);
  builder.AddFds("arg2=%D", {2, 3}, ":");
  EXPECT_THAT(builder.AddVerificationRules(mock_context_.get()), Ok());
}

TEST_F(VerificationCmdlineBuilderTest, MissingOutputFdAll) {
  EXPECT_CALL(*mock_context_, AddIgnoredArgumentRule("--app-image-fd=", true))
      .WillOnce(Return(Result<void>()));

  VerificationCmdlineBuilder builder;
  builder.AddFd("--app-image-fd=%D", kMissingOutputFd);
  EXPECT_THAT(builder.AddVerificationRules(mock_context_.get()), Ok());
}

TEST_F(VerificationCmdlineBuilderTest, MissingOutputFdPartial) {
  VerificationCmdlineBuilder builder;
  builder.AddFds("--some-output-flag=%D", {1, kMissingOutputFd}, ":");
  EXPECT_THAT(builder.AddVerificationRules(mock_context_.get()), Not(Ok()));
}

TEST_F(VerificationCmdlineBuilderTest, MixValidAndUnusedFd) {
  EXPECT_CALL(*mock_context_, AddExactMatchRule("arg=!:-1", ElementsAre(1)))
      .WillOnce(Return(Result<void>()));

  VerificationCmdlineBuilder builder;
  builder.AddFds("arg=%D", {1, kUseFilePathInsteadOfFd}, ":");
  EXPECT_THAT(builder.AddVerificationRules(mock_context_.get()), Ok());
}

TEST_F(VerificationCmdlineBuilderTest, PairWithFdsInSecondary) {
  EXPECT_CALL(*mock_context_, AddExactMatchRule("--some-key", ElementsAre()))
      .WillOnce(Return(Result<void>()));
  EXPECT_CALL(*mock_context_, AddExactMatchRule("arg2=!", ElementsAre(1)))
      .WillOnce(Return(Result<void>()));

  TestVerificationCmdlineBuilder builder;
  builder.DoAddArgs({tools::CmdlineBuilderBase::ArgsWithFds{.arg = "--some-key", .fds = {}},
                     tools::CmdlineBuilderBase::ArgsWithFds{.arg = "arg2=!", .fds = {1}}});

  EXPECT_THAT(builder.AddVerificationRules(mock_context_.get()), Ok());
}

TEST_F(VerificationCmdlineBuilderTest, DisallowedSecondaryArg) {
  EXPECT_CALL(*mock_context_, AddDisallowedArgumentRule("--input-vdex-fd=", true))
      .WillOnce(Return(Result<void>()));

  // We expect NO exact match rules to be added because the secondary is disallowed,
  // and we should skip the whole group.
  EXPECT_CALL(*mock_context_, AddExactMatchRule(_, _)).Times(0);

  TestVerificationCmdlineBuilder builder;
  builder.DoAddArgs(
      {tools::CmdlineBuilderBase::ArgsWithFds{.arg = "--some-key", .fds = {}},
       tools::CmdlineBuilderBase::ArgsWithFds{.arg = "--input-vdex-fd=1", .fds = {}}});

  EXPECT_THAT(builder.AddVerificationRules(mock_context_.get()), Ok());
}

TEST_F(VerificationCmdlineBuilderTest, MixValidUnusedAndMissingFd) {
  // Mix of valid, unused, and missing -> should FAIL
  {
    TestVerificationCmdlineBuilder builder;
    builder.DoAddArgs({tools::CmdlineBuilderBase::ArgsWithFds{
        .arg = "arg=%D", .fds = {1, kUseFilePathInsteadOfFd, kMissingOutputFd}}});
    EXPECT_THAT(builder.AddVerificationRules(mock_context_.get()), Not(Ok()));
  }

  // Mix of unused and missing -> should FAIL
  {
    TestVerificationCmdlineBuilder builder;
    builder.DoAddArgs({tools::CmdlineBuilderBase::ArgsWithFds{
        .arg = "arg=%D", .fds = {kUseFilePathInsteadOfFd, kMissingOutputFd}}});
    EXPECT_THAT(builder.AddVerificationRules(mock_context_.get()), Not(Ok()));
  }
}

TEST_F(VerificationCmdlineBuilderTest, AllMissingOutputFd_Pair) {
  EXPECT_CALL(*mock_context_, AddIgnoredArgumentRule("--some-key", false))
      .WillOnce(Return(Result<void>()));
  EXPECT_CALL(*mock_context_, CombineWithPreviousMatchRule("arg2=", true))
      .WillOnce(Return(Result<void>()));

  TestVerificationCmdlineBuilder builder;
  builder.DoAddArgs(
      {tools::CmdlineBuilderBase::ArgsWithFds{.arg = "--some-key", .fds = {}},
       tools::CmdlineBuilderBase::ArgsWithFds{.arg = "arg2=!", .fds = {kMissingOutputFd}}});

  EXPECT_THAT(builder.AddVerificationRules(mock_context_.get()), Ok());
}

}  // namespace
}  // namespace artd
}  // namespace art
