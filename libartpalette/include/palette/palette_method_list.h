/*
 * Copyright (C) 2019 The Android Open Source Project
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

#ifndef ART_LIBARTPALETTE_INCLUDE_PALETTE_PALETTE_METHOD_LIST_H_
#define ART_LIBARTPALETTE_INCLUDE_PALETTE_PALETTE_METHOD_LIST_H_

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "jni.h"

// Unless explicitly mentioned otherwise, the following methods have been
// introduced in version 1 API, corresponding to SDK level 31.
#define PALETTE_METHOD_LIST(M)                                                                \
  M(PaletteSchedSetPriority, int32_t tid, int32_t java_priority)                              \
  M(PaletteSchedGetPriority, int32_t tid, /*out*/ int32_t* java_priority)                     \
  M(PaletteWriteCrashThreadStacks, const char* stacks, size_t stacks_len)                     \
  M(PaletteTraceEnabled, /*out*/ bool* enabled)                                               \
  M(PaletteTraceBegin, const char* name)                                                      \
  M(PaletteTraceEnd)                                                                          \
  M(PaletteTraceIntegerValue, const char* name, int32_t value)                                \
  M(PaletteAshmemCreateRegion, const char* name, size_t size, int* fd)                        \
  M(PaletteAshmemSetProtRegion, int, int)                                                     \
  /* Create the staging directory for on-device signing.           */                         \
  /* `staging_dir` is updated to point to a constant string in the */                         \
  /* palette implementation.                                       */                         \
  /* This method is not thread-safe.                               */                         \
  M(PaletteCreateOdrefreshStagingDirectory, /*out*/ const char** staging_dir)                 \
  M(PaletteShouldReportDex2oatCompilation, bool*)                                             \
  M(PaletteNotifyStartDex2oatCompilation, int source_fd, int art_fd, int oat_fd, int vdex_fd) \
  M(PaletteNotifyEndDex2oatCompilation, int source_fd, int art_fd, int oat_fd, int vdex_fd)   \
  M(PaletteNotifyDexFileLoaded, const char* path)                                             \
  M(PaletteNotifyOatFileLoaded, const char* path)                                             \
  M(PaletteShouldReportJniInvocations, bool*)                                                 \
  M(PaletteNotifyBeginJniInvocation, JNIEnv* env)                                             \
  M(PaletteNotifyEndJniInvocation, JNIEnv* env)                                               \
                                                                                              \
  /* Introduced in version 2 API, corresponding to SDK level 33. */                           \
  M(PaletteReportLockContention,                                                              \
    JNIEnv* env,                                                                              \
    int32_t wait_ms,                                                                          \
    const char* filename,                                                                     \
    int32_t line_number,                                                                      \
    const char* method_name,                                                                  \
    const char* owner_filename,                                                               \
    int32_t owner_line_number,                                                                \
    const char* owner_method_name,                                                            \
    const char* proc_name,                                                                    \
    const char* thread_name)                                                                  \
                                                                                              \
  /* Introduced in version 3 API, corresponding to SDK level 34. */                           \
  /* Calls through to SetTaskProfiles in libprocessgroup to set the */                        \
  /* [task profile](https:/-/source.android.com/docs/core/perf/cgroups#task-profiles-file) */ \
  /* for the given thread id. */                                                              \
  /* */                                                                                       \
  /* @param tid The thread id. */                                                             \
  /* @param profiles An array of pointers to C strings that list the task profiles to set. */ \
  /* @param profiles_len The number of elements in profiles. */                               \
  /* @return PALETTE_STATUS_OK if the call succeeded. */                                      \
  /*         PALETTE_STATUS_FAILED_CHECK_LOG if it failed. */                                 \
  /*         PALETTE_STATUS_NOT_SUPPORTED if the implementation no longer supports this */    \
  /*         call. This can happen at any future SDK level since this function wraps an */    \
  /*         internal unstable API. */                                                        \
  M(PaletteSetTaskProfiles, int32_t tid, const char* const profiles[], size_t profiles_len)   \
                                                                                              \
  /* Introduced in version 4 API, corresponding to SDK level 36. */                           \
  /* Retrieves the debug store as a string. */                                                \
  /* */                                                                                       \
  /* This function retrieves debug information stored in a predefined debug store. */         \
  /* The information retrieved are used for debugging and logging purposes. */                \
  /* */                                                                                       \
  /* @param result  A pointer to a null-terminated character array where the retrieved */     \
  /*               string will be stored. */                                                  \
  /* @param max_size The maximum number of characters to be copied into the result, */        \
  /*                 including the null terminator. It is the caller's responsibility */      \
  /*                 to ensure that the pointed by result is large enough to store */         \
  /*                 up to max_size characters. */                                            \
  /* @return PALETTE_STATUS_OK if the call succeeded. */                                      \
  /*          PALETTE_STATUS_INVALID_ARGUMENT if the pointer is a nullptr or max_size is 0 */ \
  M(PaletteDebugStoreGetString, char* result, size_t max_size)                                \
                                                                                              \
  /* Introduced in version 5 API, corresponding to SDK level 36.1. */                         \
  /* Retrieve the nice value (as used by Posix setpriority()) corresponding to a managed */   \
  /* (Java) thread priority. */                                                               \
  /* */                                                                                       \
  /* @param managed_priority  The Java priority for which we want the niceness value. */      \
  /* @param result  A pointer to an int in which to store the niceness result. */             \
  /* @return PALETTE_STATUS_OK if the call succeeded. */                                      \
  /*         PALETTE_STATUS_INVALID_ARGUMENT if the argument is not a valid Java priority. */ \
  M(PaletteMapPriority, int32_t managed_priority, /*out*/ int* result)                        \
                                                                                              \
  /* Introduced in version 6 API, corresponding to SDK level 38. */                           \
  /* Provides the same semantics as: */                                                       \
  /* syscall(SYS_futex, uint32_t *uaddr, FUTEX_WAIT_PRIVATE, val, timeout, nullptr, 0) */     \
  /* It succeeds if the syscall returned zero. Like the underlying futex call, failure */     \
  /* with EAGAIN indicates val was already not equal to *uaddr, and should usually be */      \
  /* treated as success. */                                                                   \
  /* This may additionally cause the thread stored in blocker_hint to be scheduled more */    \
  /* frequently, e.g. by decreasing its niceness to match that of the invoking thread, */     \
  /* subject to the following expectations: */                                                \
  /* - Any such scheduling adjustment should terminate within a short period after the */     \
  /*   futex is woken. A millisecond or a small fractional multiple of the wait time is */    \
  /*   considered a short period. */                                                          \
  /* - Even if blocker_hint->load() changes during the wait, at most one thread may have */   \
  /*   its scheduling priority elevated at a time. */                                         \
  /* - No thread is elevated to a real-time priority, or a state in which it can never be */  \
  /*   preempted by another SCHED_OTHER thread. */                                            \
  /* - Any priority adjustment will not affect the priority value retrieved by */             \
  /*   getpriority() or similar APIs. */                                                      \
  /* If blocker_hint->load() is not a valid thread id, the call will still succeed. */        \
  M(PaletteWaitPrivateWithBlockerHint,                                                        \
    uint32_t* uaddr,                                                                          \
    uint32_t val,                                                                             \
    const struct timespec* timeout,                                                           \
    _Atomic(pid_t)* blocker_hint)

#endif  // ART_LIBARTPALETTE_INCLUDE_PALETTE_PALETTE_METHOD_LIST_H_
