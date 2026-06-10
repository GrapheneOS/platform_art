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

#ifndef ART_RUNTIME_INTERPRETER_MTERP_NTERP_ENTRYPOINTS_H_
#define ART_RUNTIME_INTERPRETER_MTERP_NTERP_ENTRYPOINTS_H_

#include <math.h>

#include "arch/instruction_set.h"
#include "entrypoints/entrypoint_utils.h"
#include "nterp_entrypoints_list.h"

namespace art HIDDEN {
namespace mirror {
class Array;
class Class;
template<class MirrorType> class CompressedReference;
class Object;
class String;
class Throwable;
template<class T> class PrimitiveArray;
using ByteArray = PrimitiveArray<int8_t>;
using CharArray = PrimitiveArray<uint16_t>;
}  // namespace mirror

class ArtMethod;
template<class MirrorType> class GcRoot;
template<class MirrorType> class StackReference;
class Thread;
class Context;
enum class DeoptimizationKind;
namespace jit {
struct OsrData;
}  // namespace jit

// Define a macro that will extract information from NTERP_ENTRYPOINT_LIST to create a function
// declaration.
#define DECLARE_NTERP_ENTRYPOINT(name, attr, rettype, ...) \
  extern "C" rettype name(__VA_ARGS__) attr;

// Declare all nterp entrypoints.
NTERP_ENTRYPOINT_LIST(DECLARE_NTERP_ENTRYPOINT)
NTERP_ARM_ENTRYPOINT_LIST(DECLARE_NTERP_ENTRYPOINT)
#undef DECLARE_NTERP_ENTRYPOINT

}  // namespace art

#endif  // ART_RUNTIME_INTERPRETER_MTERP_NTERP_ENTRYPOINTS_H_
