/*
 * Copyright (C) 2022 The Android Open Source Project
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

#ifndef ART_LIBARTTOOLS_INCLUDE_TOOLS_CMDLINE_BUILDER_H_
#define ART_LIBARTTOOLS_INCLUDE_TOOLS_CMDLINE_BUILDER_H_

#include <algorithm>
#include <iterator>
#include <string>
#include <string_view>
#include <vector>

#include "android-base/logging.h"
#include "android-base/stringprintf.h"
#include "android-base/strings.h"

namespace art {
namespace tools {

namespace internal {

constexpr bool ContainsOneFormatSpecifier(std::string_view format, char specifier) {
  int count = 0;
  size_t pos = 0;
  while ((pos = format.find('%', pos)) != std::string_view::npos) {
    if (pos == format.length() - 1) {
      // Invalid trailing '%'.
      return false;
    }
    if (format[pos + 1] == specifier) {
      count++;
    } else if (format[pos + 1] != '%') {
      // "%%" is okay. Otherwise, it's a wrong specifier.
      return false;
    }
    pos += 2;
  }
  return count == 1;
}

}  // namespace internal

class CmdlineBuilderBase {
 public:
  struct ArgsWithFds {
    std::string_view arg;
    std::vector<int> fds;
  };

  CmdlineBuilderBase() = default;
  CmdlineBuilderBase(const CmdlineBuilderBase&) = default;
  CmdlineBuilderBase(CmdlineBuilderBase&& other) = default;
  CmdlineBuilderBase& operator=(CmdlineBuilderBase&& other) noexcept = default;
  CmdlineBuilderBase& operator=(const CmdlineBuilderBase&) = default;
  virtual ~CmdlineBuilderBase() = default;

  // Adds an argument as-is.
  CmdlineBuilderBase& Add(std::string_view arg) {
    return DoAddArgs({ArgsWithFds{.arg = arg, .fds = {}}});
  }

  // Same as above but adds a runtime argument.
  CmdlineBuilderBase& AddRuntime(std::string_view arg) {
    std::vector<ArgsWithFds> args;
    args.emplace_back(ArgsWithFds{.arg = "--runtime-arg", .fds = {}});
    args.emplace_back(ArgsWithFds{.arg = arg, .fds = {}});
    return DoAddArgs(std::move(args));
  }

  // Adds a string value formatted by the format string.
  //
  // Usage: Add("--arg=%s", "value")
  CmdlineBuilderBase& Add(const char* arg_format, const std::string& value)
      __attribute__((enable_if(internal::ContainsOneFormatSpecifier(arg_format, 's'),
                               "'arg' must be a string literal that contains '%s'"))) {
    return Add(android::base::StringPrintf(arg_format, value.c_str()));
  }

  // Same as above but adds a runtime argument.
  CmdlineBuilderBase& AddRuntime(const char* arg_format, const std::string& value)
      __attribute__((enable_if(internal::ContainsOneFormatSpecifier(arg_format, 's'),
                               "'arg' must be a string literal that contains '%s'"))) {
    return AddRuntime(android::base::StringPrintf(arg_format, value.c_str()));
  }

  // Adds a list of file descriptors formatted by the format string.
  //
  // Usage: AddFds("--arg=%D", {1, 2, 3})
  CmdlineBuilderBase& AddFds(const char* arg,
                             std::vector<int> fds,
                             const std::string_view delimiter)
      __attribute__((enable_if(internal::ContainsOneFormatSpecifier(arg, 'D'),
                               "'arg' must be a string literal that contains '%D'"))) {
    std::string formatted = FormatFdArg(arg, fds, delimiter);
    return DoAddArgs({ArgsWithFds{.arg = formatted, .fds = std::move(fds)}});
  }

  CmdlineBuilderBase& AddFd(const char* arg, int fd)
      __attribute__((enable_if(internal::ContainsOneFormatSpecifier(arg, 'D'),
                               "'arg' must be a string literal that contains '%D'"))) {
    std::string formatted_arg = FormatFdArg(arg, {fd}, "");
    return DoAddArgs({ArgsWithFds{.arg = formatted_arg, .fds = {fd}}});
  }

  CmdlineBuilderBase& AddRuntimeFds(const char* arg,
                                    std::vector<int> fds,
                                    const std::string_view delimiter)
      __attribute__((enable_if(internal::ContainsOneFormatSpecifier(arg, 'D'),
                               "'arg' must be a string literal that contains '%D'"))) {
    std::string formatted = FormatFdArg(arg, fds, delimiter);
    return DoAddArgs({ArgsWithFds{.arg = "--runtime-arg", .fds = {}},
                      ArgsWithFds{.arg = formatted, .fds = std::move(fds)}});
  }

  CmdlineBuilderBase& AddRuntimeFd(const char* arg, int fd)
      __attribute__((enable_if(internal::ContainsOneFormatSpecifier(arg, 'D'),
                               "'arg' must be a string literal that contains '%D'"))) {
    std::string formatted_arg = FormatFdArg(arg, {fd}, "");
    return DoAddArgs({ArgsWithFds{.arg = "--runtime-arg", .fds = {}},
                      ArgsWithFds{.arg = formatted_arg, .fds = {fd}}});
  }

  // Adds an integer value formatted by the format string.
  //
  // Usage: Add("--flag=%d", 123)
  CmdlineBuilderBase& Add(const char* arg_format, int value)
      __attribute__((enable_if(internal::ContainsOneFormatSpecifier(arg_format, 'd'),
                               "'arg' must be a string literal that contains '%d'"))) {
    return Add(android::base::StringPrintf(arg_format, value));
  }

  // Same as above but adds a runtime argument.
  CmdlineBuilderBase& AddRuntime(const char* arg_format, int value)
      __attribute__((enable_if(internal::ContainsOneFormatSpecifier(arg_format, 'd'),
                               "'arg' must be a string literal that contains '%d'"))) {
    return AddRuntime(android::base::StringPrintf(arg_format, value));
  }

  // Adds a string value formatted by the format string if the value is non-empty. Does nothing
  // otherwise.
  //
  // Usage: AddIfNonEmpty("--flag=%s", "value")
  CmdlineBuilderBase& AddIfNonEmpty(const char* arg_format, const std::string& value)
      __attribute__((enable_if(internal::ContainsOneFormatSpecifier(arg_format, 's'),
                               "'arg' must be a string literal that contains '%s'"))) {
    return AddIf(!value.empty(), android::base::StringPrintf(arg_format, value.c_str()));
  }

  // Same as above but adds a runtime argument.
  CmdlineBuilderBase& AddRuntimeIfNonEmpty(const char* arg_format, const std::string& value)
      __attribute__((enable_if(internal::ContainsOneFormatSpecifier(arg_format, 's'),
                               "'arg' must be a string literal that contains '%s'"))) {
    return AddRuntimeIf(!value.empty(), android::base::StringPrintf(arg_format, value.c_str()));
  }

  // Adds an argument as-is if the boolean value is true. Does nothing otherwise.
  CmdlineBuilderBase& AddIf(bool value, std::string_view arg) {
    if (value) {
      Add(arg);
    }
    return *this;
  }

  // Same as above but adds a runtime argument.
  CmdlineBuilderBase& AddRuntimeIf(bool value, std::string_view arg) {
    if (value) {
      AddRuntime(arg);
    }
    return *this;
  }

 protected:
  virtual std::string FormatFdArg(std::string_view format_string,
                                  const std::vector<int>& fds,
                                  std::string_view delimiter) = 0;

  virtual CmdlineBuilderBase& DoAddArgs(std::vector<ArgsWithFds>&& args) = 0;
};

// A util class that builds cmdline arguments.
class CmdlineBuilder : public CmdlineBuilderBase {
 public:
  // Returns all arguments.
  const std::vector<std::string>& Get() const { return elements_; }
  CmdlineBuilder() = default;
  CmdlineBuilder& operator=(CmdlineBuilder&& other) noexcept = default;
  CmdlineBuilder(const CmdlineBuilder&) = default;
  CmdlineBuilder(CmdlineBuilder&& other) = default;
  CmdlineBuilder& operator=(const CmdlineBuilder&) = default;

 protected:
  std::string FormatFdArg(std::string_view format_string,
                          const std::vector<int>& fds,
                          std::string_view delimiter) override {
    constexpr std::string_view kFormat("%D");
    std::string result(format_string);
    size_t pos = result.find(kFormat, 0);
    DCHECK_NE(pos, std::string::npos);
    result.replace(pos, kFormat.length(), android::base::Join(fds, delimiter));
    return result;
  }

  CmdlineBuilderBase& DoAddArgs(std::vector<ArgsWithFds>&& args) override {
    for (auto& [arg, _fds] : args) {
      elements_.emplace_back(arg);
    }
    return *this;
  }

 public:
  // Concatenates this builder with another. Returns the concatenated result and nullifies the input
  // builder.
  CmdlineBuilder& Concat(CmdlineBuilder&& other) {
    elements_.reserve(elements_.size() + other.elements_.size());
    std::move(other.elements_.begin(), other.elements_.end(), std::back_inserter(elements_));
    other.elements_.clear();
    return *this;
  }

 private:
  std::vector<std::string> elements_;
};

}  // namespace tools
}  // namespace art

#endif  // ART_LIBARTTOOLS_INCLUDE_TOOLS_CMDLINE_BUILDER_H_
