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

#include "arch/instruction_set.h"
#include "base/array_ref.h"
#include "base/bit_utils.h"
#include "base/globals.h"
#include "base/macros.h"
#include "dex/dex_instruction.h"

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

// For Arm/Arm64:
//
// In order to dispatch to an opcode handler quicker and easier than computing the entire address
// each time, we can instead insert bits from the opcode itself into a register (<x|r>IBASE) which
// holds an address corresponding to the start of the handler set. Assuming the start of the
// handler set is aligned correctly, this will form a full address that we can branch to in order
// to dispatch.
//
// There are 256 opcodes which means we need 8 bits to fully represent these. Because each opcode
// handler is 64 bytes, the total size of a handler set is 16KiB meaning the start of the handler
// set should be aligned to 16KiB in order to allow us to insert bits without corrupting the
// address. Therefore we take the opcode from the low 8 bits of the 16-bit instruction and insert
// them into bits 13:6 of the register holding the 16KiB-aligned base.
//
// However, with 4KiB pages, `libart.so` is loaded only on a 4KiB-aligned address. Therefore we
// emit four sets of nterp handlers, with a 4KiB gap between them, ensuring that one of them will
// start at a 16KiB-aligned address. We fill the 4KiB gaps with slow-path code. The bits 12-13 of
// the last handler set address tell us how many times we need to subtract the 20KiB distance to
// get the address of the aligned handler set,
//     nterp3_op_nop - ((nterp3_op_nop >> 12) & 3) * 20KiB .
//
// To shorten the initialization sequence, we subtract only 16KiB per handler set as the remaining
// 4KiB only clears bits 13:12 which shall be replaced by the opcode anyway.
//
// Handler set layout (arm/arm64):
//
//   +---------------------+  <- nterp0_op_nop (artNterpAsmInstructionStart)
//   |                     |
//   |  nterp0_* handlers  |  size kNterpHandlerSetSize (16KiB on arm/arm64)
//   |                     |
//   +---------------------+
//   | nterp0_* slow paths |  size kNterpHandlerSetGap (4KiB)
//   +---------------------+  <- nterp1_op_nop
//   |                     |
//   |  nterp1_* handlers  |
//   |                     |
//   +---------------------+
//   | nterp1_* slow paths |
//   +---------------------+  <- nterp2_op_nop
//   |                     |
//   |  nterp2_* handlers  |
//   |                     |
//   +---------------------+
//   | nterp2_* slow paths |
//   +---------------------+  <- nterp3_op_nop
//   |                     |
//   |  nterp3_* handlers  |
//   |                     |
//   +---------------------+  <- artNterpAsmInstructionEnd
//   | nterp3_* slow paths |
//   +---------------------+
//
// Note: Slow paths for the last handler set are located after the `artNterpAsmInstructionEnd`.

// The maximum size for each nterp opcode handler.
#if defined(__aarch64__) || defined(__arm__)
constexpr size_t kNterpHandlerSize = 64;
#else
constexpr size_t kNterpHandlerSize = 128;
#endif

// The size of each set of nterp opcode handlers, e.g.: 256 opcodes * 64 bytes = 16KiB.
constexpr size_t kNterpHandlerSetSize = kNumPackedOpcodes * kNterpHandlerSize;

// We want a handler set aligned to the handler set size however libart.so is only guaranteed
// to be mapped with alignment to the page size. If the page size is smaller than the handler set
// size, then multiple handler sets are used to ensure one of them meets the required alignment.
constexpr size_t kNterpHandlerSetAlignment = std::min(kNterpHandlerSetSize, kMinPageSize);

// For arm and arm64, we have multiple sets of opcode handlers to align one set to
// kNterpHandlerSetSize. As we are only guaranteed a minimum of kNterpHandlerSetAlignment, each
// handler set is offset by kNterpHandlerSetAlignment to ensure one is aligned with the
// kNterpHandlerSetSize.
static constexpr size_t kNterpNumOfSets =
    (kRuntimeQuickCodeISA == InstructionSet::kArm || kRuntimeQuickCodeISA == InstructionSet::kArm64)
        ? kNterpHandlerSetSize / kNterpHandlerSetAlignment
        : 1;

// The gap between nterp handler sets to achieve the required alignment for quick opcode dispatch.
// Slow paths are stored in the gap.
// We want to offset each set by the alignment that we have in order for one of the sets to meet
// the required alignment.
constexpr size_t kNterpHandlerSetGap = kNterpHandlerSetAlignment;

#if defined(__aarch64__) || defined(__arm__)
// Nterp details used in fault handlers to:
// - identify whether a return PC is inside the `aget*`/`aput*` handler block.
// - find the saved dex PC in the nterp frame (register and stack offset).

extern "C" HIDDEN void nterp3_op_nop();
extern "C" HIDDEN void nterp3_op_aget();
static constexpr auto kNterpLastOpNop = &nterp3_op_nop;
static constexpr auto kNterpLastOpAget = &nterp3_op_aget;
static_assert(kNterpNumOfSets == 4);

static constexpr size_t kNterpAgetAputHandlersSize =
    (/* aget */ 7 + /* aput */ 7) * kNterpHandlerSize;

// Return the start address of the aligned nterp `aget*`/`aput*` handler block.
uintptr_t nterp_op_aget_start();

#if defined(__aarch64__)
static constexpr size_t kNterpDexPcReg = 22;
static constexpr size_t kNterpRefsReg = 25;
static constexpr size_t kNterpExportedDexPcOffset = 16;  // Below refs.

#elif defined(__arm__)
static constexpr size_t kNterpExportedDexPcOffset = 8;  // Below refs.
#endif  // defined(__aarch64__)
#endif  // defined(__aarch64__) || defined(__arm__)

}  // namespace interpreter
}  // namespace art

#endif  // ART_RUNTIME_INTERPRETER_MTERP_NTERP_H_
