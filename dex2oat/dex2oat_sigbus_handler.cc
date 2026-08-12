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

#include "dex2oat_sigbus_handler.h"

#include <signal.h>
#include <sys/mman.h>
#include <sys/stat.h>

#include "base/logging.h"
#include "base/utils.h"

namespace art HIDDEN {

class Dex2oatSigbusRegion {
 public:
  Dex2oatSigbusRegion(const void* begin, size_t size, int fd, size_t offset, std::string_view name)
      : next_(nullptr),
        begin_(begin),
        size_(size),
        fd_(fd),
        offset_(offset),
        name_(ExtractName(name)) {}

  std::atomic<Dex2oatSigbusRegion*>* GetAddressOfNext() {
    return &next_;
  }

  bool IsRegion(const void* begin, size_t size) {
    DCHECK_IMPLIES(begin == begin_, size == size_);
    return begin == begin_;
  }

  bool Contains(uintptr_t address) const {
    return address - reinterpret_cast<uintptr_t>(begin_) < size_;
  }

  void LogSigbusExit(uintptr_t address) const {
    DCHECK(Contains(address));
    const void* addr = reinterpret_cast<const void*>(address);
    struct stat s;
    int rc = TEMP_FAILURE_RETRY(fstat(fd_, &s));
    if (rc != -1) {
      LOG(FATAL_WITHOUT_ABORT)
          << "Out of disk space? SIGBUS at address " << addr << " in region at " << begin_
          << ", size " << size_ << ", file offset " << offset_ << " in " << name_.data()
          << ", file size " << s.st_size;
    } else {
      LOG(FATAL_WITHOUT_ABORT)
          << "Out of disk space? SIGBUS at address " << addr << " in region at " << begin_
          << ", size " << size_ << ", file offset " << offset_ << " in " << name_.data()
          << "; failed to get file size: " << strerror(errno);
    }
  }

 private:
  static constexpr size_t kNameStorageSize = 24u;

  // Extract zero-terminated tail from `name`.
  static std::array<char, kNameStorageSize> ExtractName(std::string_view name) {
    if (name.length() > kNameStorageSize - 1u) {
      name.remove_prefix(name.length() - (kNameStorageSize - 1u));
      DCHECK_EQ(name.length() , kNameStorageSize - 1u);
    }
    std::array<char, kNameStorageSize> result{};
    memcpy(result.data(), name.data(), name.length());
    result[name.length()] = 0;
    return result;
  }

  std::atomic<Dex2oatSigbusRegion*> next_;
  const void* const begin_;
  const size_t size_;
  const int fd_;
  const size_t offset_;
  const std::array<char, kNameStorageSize> name_;
};

static std::atomic<Dex2oatSigbusRegion*> gFirstRegion(nullptr);
static int gPid = -1;  // Only for `DCHECK()`.

void Dex2oatSigbusHandler::RegisterRegion(
    const void* begin, size_t size, int fd, size_t offset, std::string_view name) {
  Dex2oatSigbusRegion* region = new Dex2oatSigbusRegion(begin, size, fd, offset, name);
  CHECK(region != nullptr);
  // Can be called from multiple threads, so make the `gFirstRegion` store a release operation.
  // This is probably unnecessary as access to regions registered from different threads
  // should be guarded by a mutex in the caller, for example in the `SwapSpace`.
  Dex2oatSigbusRegion* old_first = gFirstRegion.load(std::memory_order_relaxed);
  do {
    region->GetAddressOfNext()->store(old_first, std::memory_order_relaxed);
  } while (!gFirstRegion.compare_exchange_strong(old_first, region, std::memory_order_release));
}

void Dex2oatSigbusHandler::UnregisterRegion(const void* begin, size_t size) {
  // Only allowed on the main thread with no other threads running. Use relaxed atomics.
  DCHECK_EQ(gPid, GetTid());
  std::atomic<Dex2oatSigbusRegion*>* before_next = &gFirstRegion;
  while (true) {
    Dex2oatSigbusRegion* next = before_next->load(std::memory_order_relaxed);
    DCHECK(next != nullptr);
    if (next->IsRegion(begin, size)) {
      Dex2oatSigbusRegion* tail = next->GetAddressOfNext()->load(std::memory_order_relaxed);
      before_next->store(tail, std::memory_order_relaxed);
      delete next;
      return;
    }
    before_next = next->GetAddressOfNext();
  }
}

Dex2oatSigbusHandler::Dex2oatSigbusHandler(int return_code)
    : FaultHandler(Signal()),
      return_code_(return_code) {
  DCHECK_NE(return_code, 0);
  // `Dex2oatSigbusHandler` is constructed on the main thread.
  if (kIsDebugBuild) {
    gPid = GetTid();
  }
}

bool Dex2oatSigbusHandler::Action(int sig, siginfo_t* siginfo, [[maybe_unused]] void* context) {
  DCHECK_EQ(Signal(), sig);

  uintptr_t fault_address = reinterpret_cast<uintptr_t>(siginfo->si_addr);
  for (Dex2oatSigbusRegion* region = gFirstRegion.load(std::memory_order_acquire);
       region != nullptr;
       region = region->GetAddressOfNext()->load(std::memory_order_relaxed)) {
    if (region->Contains(fault_address)) {
      region->LogSigbusExit(fault_address);
      _exit(return_code_);
    }
  }

  return false;  // Return false since we want to propagate the fault to the main signal handler.
}

}   // namespace art
