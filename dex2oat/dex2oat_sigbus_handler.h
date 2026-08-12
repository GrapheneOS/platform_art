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


#ifndef ART_DEX2OAT_DEX2OAT_SIGBUS_HANDLER_H_
#define ART_DEX2OAT_DEX2OAT_SIGBUS_HANDLER_H_

#include <signal.h>

#include "base/macros.h"
#include "base/stl_util.h"  // For `UniqueCPtr<>`.
#include "fault_handler.h"

namespace art HIDDEN {

//
// Signal handler for graceful exit when receiving SIGBUS in mmapped regions.
//
// The man pages for `mmap` explain that SIGBUS can be delivered for access to a page of
// the mapped region that lies beyond the end of the mapped file. However, this seems to
// be too narrow and `dex2oat` should not hit this under normal circumstances.
//
// According to https://en.wikipedia.org/wiki/Bus_error , Linux can signal a bus error
// when virtual memory pages cannot be paged in. That can include many different failures.
// Since setting the file size may not immediately allocate blocks on the underlying file
// system, an attempt to allocate blocks later when writing to the mapped region may fail
// due to running out of disk space. It may also fail when the kernel fails to allocate
// a new page, or required page table data, though the kernel may choose other ways to
// handle these OOM situations, for example SIGKILL.
//
class Dex2oatSigbusHandler final : public FaultHandler {
 public:
  explicit Dex2oatSigbusHandler(int return_code);

  // Register a mapped region.
  //
  // This is done either on the main thread when no other threads are running (for output files),
  // or by the `SwapSpace` under its own mutex that guards allocations in the mapped region.
  //
  // The `fd`, `offset` and `name` shall be used for logging when we receive SIGBUS
  // the specified region. If `name` is too long, only its tail shall be recorded.
  static void RegisterRegion(
      const void* begin, size_t size, int fd, size_t offset, std::string_view name);

  // Unregister a mapped region.
  //
  // This is done on the main thread when no other threads are running.
  static void UnregisterRegion(const void* begin, size_t size);

  bool Action(int sig, siginfo_t* siginfo, void* context) override;

  constexpr static bool IsGeneratedCodeHandler() { return false; }
  constexpr static int Signal() { return SIGBUS; }

 private:
  int return_code_;

  DISALLOW_COPY_AND_ASSIGN(Dex2oatSigbusHandler);
};

class ScopedDex2oatSigbusHandlerRegion {
 public:
  ScopedDex2oatSigbusHandlerRegion(
      const void* begin, size_t size, int fd, size_t offset, std::string_view name)
      : begin_(begin), size_(size) {
    DCHECK(begin != nullptr);
    Dex2oatSigbusHandler::RegisterRegion(begin, size, fd, offset, name);
  }

  ScopedDex2oatSigbusHandlerRegion(ScopedDex2oatSigbusHandlerRegion&& other)
      : begin_(other.begin_), size_(other.size_) {
    other.begin_ = nullptr;
  }

  ~ScopedDex2oatSigbusHandlerRegion() {
    if (begin_ != nullptr) {
      Dex2oatSigbusHandler::UnregisterRegion(begin_, size_);
    }
  }

 private:
  const void* begin_;
  const size_t size_;
};

}  // namespace art

#endif  // ART_DEX2OAT_DEX2OAT_SIGBUS_HANDLER_H_
