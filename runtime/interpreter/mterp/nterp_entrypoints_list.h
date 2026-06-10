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

#ifndef ART_RUNTIME_INTERPRETER_MTERP_NTERP_ENTRYPOINTS_LIST_H_
#define ART_RUNTIME_INTERPRETER_MTERP_NTERP_ENTRYPOINTS_LIST_H_

// All nterp entrypoints, i.e.: C++ entrypoint functions called from nterp assembly code.
// Format is name, attribute, return type, argument types.
#define NTERP_ENTRYPOINT_LIST(V)                                                           \
  V(NterpGetShorty, REQUIRES_SHARED(Locks::mutator_lock_), const char*, ArtMethod* method) \
  V(NterpGetShortyFromMethodId,                                                            \
    REQUIRES_SHARED(Locks::mutator_lock_),                                                 \
    const char*,                                                                           \
    ArtMethod* caller,                                                                     \
    uint32_t method_index)                                                                 \
  V(NterpGetShortyFromInvokePolymorphic,                                                   \
    REQUIRES_SHARED(Locks::mutator_lock_),                                                 \
    const char*,                                                                           \
    ArtMethod* caller,                                                                     \
    uint16_t* dex_pc_ptr)                                                                  \
  V(NterpGetShortyFromInvokeCustom,                                                        \
    REQUIRES_SHARED(Locks::mutator_lock_),                                                 \
    TwoWordReturn,                                                                         \
    ArtMethod* caller,                                                                     \
    uint16_t* dex_pc_ptr)                                                                  \
  V(NterpGetMethod,                                                                        \
    LIBART_PROTECTED REQUIRES_SHARED(Locks::mutator_lock_),                                \
    size_t,                                                                                \
    Thread* self,                                                                          \
    ArtMethod* caller,                                                                     \
    const uint16_t* dex_pc_ptr,                                                            \
    uint32_t* registers)                                                                   \
  V(NterpGetStaticField,                                                                   \
    LIBART_PROTECTED REQUIRES_SHARED(Locks::mutator_lock_),                                \
    uint64_t,                                                                              \
    Thread* self,                                                                          \
    ArtMethod* caller,                                                                     \
    const uint16_t* dex_pc_ptr,                                                            \
    size_t resolve_field_type)                                                             \
  V(NterpGetLocalStaticField,                                                              \
    REQUIRES_SHARED(Locks::mutator_lock_),                                                 \
    uint64_t,                                                                              \
    mirror::Class* cls,                                                                    \
    const uint16_t* dex_pc_ptr)                                                            \
  V(NterpGetLocalStaticFieldForSPutObject,                                                 \
    REQUIRES_SHARED(Locks::mutator_lock_),                                                 \
    uint64_t,                                                                              \
    mirror::Class* cls,                                                                    \
    const uint16_t* dex_pc_ptr)                                                            \
  V(NterpGetLocalInstanceField,                                                            \
    REQUIRES_SHARED(Locks::mutator_lock_),                                                 \
    size_t,                                                                                \
    mirror::Class* cls,                                                                    \
    const uint16_t* dex_pc_ptr)                                                            \
  V(NterpGetLocalInstanceFieldForIPutObject,                                               \
    REQUIRES_SHARED(Locks::mutator_lock_),                                                 \
    size_t,                                                                                \
    mirror::Class* cls,                                                                    \
    const uint16_t* dex_pc_ptr)                                                            \
  V(NterpGetInstanceFieldOffset,                                                           \
    LIBART_PROTECTED REQUIRES_SHARED(Locks::mutator_lock_),                                \
    uint32_t,                                                                              \
    Thread* self,                                                                          \
    ArtMethod* caller,                                                                     \
    const uint16_t* dex_pc_ptr,                                                            \
    uint32_t* registers)                                                                   \
  V(NterpGetClass,                                                                         \
    REQUIRES_SHARED(Locks::mutator_lock_),                                                 \
    mirror::Object*,                                                                       \
    Thread* self,                                                                          \
    ArtMethod* caller,                                                                     \
    uint16_t* dex_pc_ptr)                                                                  \
  V(NterpAllocateObject,                                                                   \
    REQUIRES_SHARED(Locks::mutator_lock_),                                                 \
    mirror::Object*,                                                                       \
    Thread* self,                                                                          \
    ArtMethod* caller,                                                                     \
    uint16_t* dex_pc_ptr)                                                                  \
  V(NterpLoadObject,                                                                       \
    REQUIRES_SHARED(Locks::mutator_lock_),                                                 \
    mirror::Object*,                                                                       \
    Thread* self,                                                                          \
    ArtMethod* caller,                                                                     \
    uint16_t* dex_pc_ptr)                                                                  \
  V(NterpUnimplemented, , void, void)                                                      \
  V(NterpFilledNewArray,                                                                   \
    REQUIRES_SHARED(Locks::mutator_lock_),                                                 \
    mirror::Object*,                                                                       \
    Thread* self,                                                                          \
    ArtMethod* caller,                                                                     \
    uint32_t* registers,                                                                   \
    uint16_t* dex_pc_ptr)                                                                  \
  V(NterpFilledNewArrayRange,                                                              \
    REQUIRES_SHARED(Locks::mutator_lock_),                                                 \
    mirror::Object*,                                                                       \
    Thread* self,                                                                          \
    ArtMethod* caller,                                                                     \
    uint32_t* registers,                                                                   \
    uint16_t* dex_pc_ptr)                                                                  \
  V(NterpHotMethod,                                                                        \
    REQUIRES_SHARED(Locks::mutator_lock_),                                                 \
    jit::OsrData*,                                                                         \
    ArtMethod* method,                                                                     \
    uint16_t* dex_pc_ptr,                                                                  \
    uint32_t* vregs)                                                                       \
  V(NterpDoPackedSwitch,                                                                   \
    REQUIRES_SHARED(Locks::mutator_lock_),                                                 \
    ssize_t,                                                                               \
    const uint16_t* switchData,                                                            \
    int32_t testVal)                                                                       \
  V(NterpDoSparseSwitch,                                                                   \
    REQUIRES_SHARED(Locks::mutator_lock_),                                                 \
    ssize_t,                                                                               \
    const uint16_t* switchData,                                                            \
    int32_t testVal)                                                                       \
  V(NterpFree, , void, void* val)                                                          \
  V(NterpFmod, , double, double x, double y)                                               \
  V(NterpFmodF, , float, float x, float y)

#if defined(__arm__)
#define NTERP_ARM_ENTRYPOINT_LIST(V)            \
  V(NterpStoreArm32Fprs, , void,                \
      const char* shorty,                       \
      uint32_t* registers,                      \
      uint32_t* stack_args,                     \
      const uint32_t* fprs)                     \
  V(NterpSetupArm32Fprs, , void,                \
      const char* shorty,                       \
      uint32_t dex_register,                    \
      uint32_t stack_index,                     \
      uint32_t* fprs,                           \
      uint32_t* registers,                      \
      uint32_t* stack_args)
#else
#define NTERP_ARM_ENTRYPOINT_LIST(V)
#endif

#endif  // ART_RUNTIME_INTERPRETER_MTERP_NTERP_ENTRYPOINTS_LIST_H_
