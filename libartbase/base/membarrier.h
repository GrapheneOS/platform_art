/*
 * Copyright (C) 2018 The Android Open Source Project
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

#ifndef ART_LIBARTBASE_BASE_MEMBARRIER_H_
#define ART_LIBARTBASE_BASE_MEMBARRIER_H_

#if __has_include(<sys/membarrier.h>)

#include <sys/membarrier.h>

#elif __has_include(<linux/membarrier.h>)

#include <linux/membarrier.h>

#endif  // __has_include(<sys/membarrier.h>)

namespace art {

// Call membarrier(2) if available on platform and return result. This method can fail if the
// command is not supported by the kernel. The underlying system call is linux specific.
//
// Wraps either the C library membarrier(2) function (if available and supported by the
// target API level) or falls back to direct syscall(__NR_membarrier, ...).
int membarrier(int command);

}  // namespace art

#endif  // ART_LIBARTBASE_BASE_MEMBARRIER_H_
