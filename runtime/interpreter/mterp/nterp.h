/*
 * Copyright (C) 2020 The Android Open Source Project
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

#ifndef ART_RUNTIME_INTERPRETER_MTERP_NTERP_H_
#define ART_RUNTIME_INTERPRETER_MTERP_NTERP_H_

#include "base/array_ref.h"
#include "base/bit_utils.h"
#include "base/globals.h"
#include "base/macros.h"

extern "C" void* artNterpAsmInstructionStart[];
extern "C" void* artNterpAsmInstructionEnd[];

namespace art HIDDEN {

class ArtMethod;

namespace interpreter {

void CheckNterpAsmConstants();
bool IsNterpSupported();
bool CanRuntimeUseNterp();
const void* GetNterpEntryPoint();
const void* GetNterpWithClinitEntryPoint();
ArrayRef<const uint8_t> NterpWithClinitImpl();
ArrayRef<const uint8_t> NterpImpl();

// Flags for the nterp invokeinterface cache:
// - Bit 0 (0x1): indicates the method is defined in java.lang.Object.
// - Bit 1 (0x2): indicates the Object method is final (we can call it directly).
static constexpr size_t kNterpInterfaceOnObjectFlag = 0x1;
static constexpr size_t kNterpInterfaceOnObjectClassFinalFlag = 0x2;
static constexpr size_t kNterpInterfaceOnObjectFinalFlag =
    kNterpInterfaceOnObjectFlag | kNterpInterfaceOnObjectClassFinalFlag;  // 0x3

constexpr uint16_t kNterpHotnessValue = 0;

// Check if a cache value is an nterp encoded method pointer (MSB is 1).
inline constexpr bool IsNterpEncodedMethodPointer(uintptr_t value) {
  return (value & (1ULL << (BitSizeOf<uintptr_t>() - 1))) != 0;
}

// Decode an nterp encoded method pointer.
inline constexpr ArtMethod* NterpDecodeMethodPointer(uintptr_t encoded) {
  DCHECK(IsNterpEncodedMethodPointer(encoded));
  return reinterpret_cast<ArtMethod*>(encoded << 1);
}

// The maximum we allow an nterp frame to be.
constexpr size_t kNterpMaxFrame = 3 * KB;

// The maximum size for each nterp opcode handler.
#if defined(__aarch64__) || defined(__arm__)
constexpr size_t kNterpHandlerSize = 64;
#else
constexpr size_t kNterpHandlerSize = 128;
#endif

}  // namespace interpreter
}  // namespace art

#endif  // ART_RUNTIME_INTERPRETER_MTERP_NTERP_H_
