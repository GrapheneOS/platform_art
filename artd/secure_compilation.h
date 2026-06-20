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
#ifndef ART_ARTD_SECURE_COMPILATION_H_
#define ART_ARTD_SECURE_COMPILATION_H_

#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "android-base/result.h"
#include "android-base/strings.h"
#include "android-base/thread_annotations.h"
#include "android/binder_auto_utils.h"
#include "base/macros.h"
#include "compos_wrappers/verified_dex2oat/compilation.h"
#include "compos_wrappers/verified_dex2oat/verification.h"
#include "tools/cmdline_builder.h"

namespace art {
namespace artd {

// A util class that builds cmdline arguments for dex2oat running in a PVM.
class SecureCompilationResultBarrier {
 public:
  struct CompilationResult {
    uint32_t cpu_time_ms;
    uint32_t wall_time_ms;
    bool is_cancelled;
  };

  explicit SecureCompilationResultBarrier(
      std::unique_ptr<compos::SecureCompilationContextInterface> context);

  ndk::ScopedAStatus cancel();

  // Waits for the compilation result to be available. Returns an error if the compilation failed,
  // the error string will contain details about the exit code, the signal and the reason for
  // failure. On success the compilation result will be returned. On a successful compilation the
  // cpu_time and wall_time will be set to the compilation times in milliseconds. On a cancelled
  // compilation the is_cancelled flag will be set to true.
  android::base::Result<void> StartCompilation(int manifest_fd, uint32_t timeout_seconds);
  android::base::Result<CompilationResult> WaitForCompilationResult();

 private:
  void OnSuccess(const compos::SecureCompilationContextInterface::SuccessMetrics& metrics_result);
  void OnFailure(const compos::SecureCompilationContextInterface::FailureMetrics& metrics_result);

  std::mutex mu_;
  std::condition_variable cv_;
  std::optional<android::base::Result<CompilationResult>> result_ GUARDED_BY(mu_);
  const std::unique_ptr<compos::SecureCompilationContextInterface> context_;
  std::function<void(const compos::SecureCompilationContextInterface::SuccessMetrics&)>
      on_success_callback_;
  std::function<void(const compos::SecureCompilationContextInterface::FailureMetrics&)>
      on_failure_callback_;
};

class VerificationCmdlineBuilder : public tools::CmdlineBuilderBase {
 public:
  struct VerificationArgGroup {
    std::string main_arg;
    std::vector<int> fds;
    std::optional<std::string> lead_arg;
  };

  VerificationCmdlineBuilder() = default;
  VerificationCmdlineBuilder(VerificationCmdlineBuilder&&) = default;
  VerificationCmdlineBuilder& operator=(VerificationCmdlineBuilder&&) = default;

  android::base::Result<void> AddVerificationRules(
      compos::SecureVerificationContextInterface* context);

 protected:
  std::string FormatFdArg(std::string_view format_string,
                          const std::vector<int>& fds,
                          std::string_view delimiter) override;

  tools::CmdlineBuilderBase& DoAddArgs(
      std::vector<tools::CmdlineBuilderBase::ArgsWithFds>&& args) override;

 private:
  std::vector<VerificationArgGroup> verification_args_;
};

class GuestCmdlineBuilder : public tools::CmdlineBuilderBase {
 public:
  GuestCmdlineBuilder() = default;
  GuestCmdlineBuilder(GuestCmdlineBuilder&&) = default;
  GuestCmdlineBuilder& operator=(GuestCmdlineBuilder&&) = default;

  android::base::Result<void> AddArgumentsToCompilationContext(
      compos::SecureCompilationContextInterface* context) {
    for (const auto& [arg, fds] : compiler_args_) {
      OR_RETURN(context->AddArg(arg, std::move(fds)));
    }
    return {};
  }

 protected:
  std::string FormatFdArg(std::string_view format_string,
                          const std::vector<int>& fds,
                          std::string_view delimiter) override;

  tools::CmdlineBuilderBase& DoAddArgs(
      std::vector<tools::CmdlineBuilderBase::ArgsWithFds>&& args) override;

 private:
  std::vector<std::pair<std::string, std::vector<int>>> compiler_args_;
};  // GuestCmdlineBuilder

}  // namespace artd
}  // namespace art

#endif  // ART_ARTD_SECURE_COMPILATION_H_
