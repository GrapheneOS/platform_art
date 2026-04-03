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

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "android-base/logging.h"
#include "android-base/result.h"
#include "android-base/strings.h"
#include "android-base/thread_annotations.h"
#include "android/binder_auto_utils.h"
#include "base/macros.h"
#include "exec_utils.h"
#include "tools/binder_utils.h"

namespace art {
namespace artd {
using ::android::base::Result;
using ::art::tools::NonFatal;
using CompOsSuccessMetrics = compos::SecureCompilationContextInterface::SuccessMetrics;
using CompOsFailureMetrics = compos::SecureCompilationContextInterface::FailureMetrics;
using CompilationResult = SecureCompilationResultBarrier::CompilationResult;

namespace {

ExecResult::Status GetExecStatus(const compos::Dex2OatStatus& status) {
  switch (status) {
    case compos::Dex2OatStatus::kTimedOut:
      return ExecResult::kTimedOut;
    case compos::Dex2OatStatus::kSignaled:
      return ExecResult::kSignaled;
    case compos::Dex2OatStatus::kStartFailed:
      return ExecResult::kStartFailed;
    case compos::Dex2OatStatus::kExited:
      return ExecResult::kExited;
    default:
      return ExecResult::kUnknown;
  }
}

}  // namespace

SecureCompilationResultBarrier::SecureCompilationResultBarrier(
    std::unique_ptr<compos::SecureCompilationContextInterface> context)
    : context_(std::move(context)) {
  on_success_callback_ = [this](const CompOsSuccessMetrics& metrics) { OnSuccess(metrics); };
  on_failure_callback_ = [this](const CompOsFailureMetrics& metrics) { OnFailure(metrics); };
}

ndk::ScopedAStatus SecureCompilationResultBarrier::cancel() {
  std::lock_guard<std::mutex> lock(mu_);
  // Compilation completion raced against cancellation and compilation
  // completion won. Drop the cancellation request.
  if (result_.has_value()) {
    return ndk::ScopedAStatus::ok();
  }
  OR_RETURN_NON_FATAL(context_->Cancel());
  result_ = CompilationResult{.is_cancelled = true};
  cv_.notify_all();
  return ndk::ScopedAStatus::ok();
}

Result<void> SecureCompilationResultBarrier::StartCompilation(int32_t manifest_fd,
                                                              uint32_t timeout_seconds) {
  return context_->StartCompilation(
      &on_success_callback_, &on_failure_callback_, manifest_fd, timeout_seconds);
}

Result<CompilationResult> SecureCompilationResultBarrier::WaitForCompilationResult() {
  std::unique_lock<std::mutex> lock(mu_);
  android::base::ScopedLockAssertion lock_assertion(mu_);
  cv_.wait(lock, [this]() {
    android::base::ScopedLockAssertion inner_lock_assertion(mu_);
    return result_.has_value();
  });
  return result_.value();
}

void SecureCompilationResultBarrier::OnSuccess(const CompOsSuccessMetrics& metrics_result) {
  std::lock_guard<std::mutex> lock(mu_);
  result_ = CompilationResult{
      .cpu_time_ms = metrics_result.cpu_time_ms,
      .wall_time_ms = metrics_result.wall_time_ms,
      .is_cancelled = false,
  };
  cv_.notify_all();
}

void SecureCompilationResultBarrier::OnFailure(const CompOsFailureMetrics& metrics_result) {
  std::lock_guard<std::mutex> lock(mu_);
  const auto& metrics = metrics_result;
  result_ = Errorf("secure compilation failed [status={},exit_code={},signal={}]: {}",
                   static_cast<int>(GetExecStatus(metrics.status)),
                   metrics.exit_code,
                   metrics.signal,
                   metrics.message);
  cv_.notify_all();
}

std::string GuestCmdlineBuilder::FormatFdArg(std::string_view flag,
                                             const std::vector<int>& fds,
                                             std::string_view delimiter) {
  std::vector<std::string> format(fds.size(), "!");
  std::string result(flag);
  constexpr std::string_view kFormatSpecifier("%D");
  size_t pos = result.find(kFormatSpecifier, 0);
  DCHECK_NE(pos, std::string::npos);
  result.replace(pos, kFormatSpecifier.size(), android::base::Join(format, delimiter));
  return result;
}

tools::CmdlineBuilderBase& GuestCmdlineBuilder::DoAddArgs(
    std::vector<CmdlineBuilderBase::ArgsWithFds>&& args) {
  for (auto& [arg, fds] : args) {
    compiler_args_.push_back({std::string(arg), std::move(fds)});
  }
  return *this;
}

}  // namespace artd
}  // namespace art
