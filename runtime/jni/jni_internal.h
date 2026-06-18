/*
 * Copyright (C) 2011 The Android Open Source Project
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

#ifndef ART_RUNTIME_JNI_JNI_INTERNAL_H_
#define ART_RUNTIME_JNI_JNI_INTERNAL_H_

#include <jni.h>
#include <iosfwd>

#include "art_field.h"
#include "base/locks.h"
#include "base/macros.h"
#include "mirror/class.h"
#include "reflective_handle.h"
#include "reflective_handle_scope.h"
#include "runtime.h"
#include "thread.h"

namespace art HIDDEN {

class ArtField;
class ArtMethod;
class ScopedObjectAccess;

const JNINativeInterface* GetJniNativeInterface();
EXPORT const JNINativeInterface* GetRuntimeShutdownNativeInterface();

int ThrowNewException(JNIEnv* env, jclass exception_class, const char* msg, jobject cause);

// Enables native stack checking for field and method resolutions via JNI. This should be called
// during runtime initialization after libjavacore and libopenjdk have been dlopen()'ed.
void JniInitializeNativeCallerCheck();

// Removes native stack checking state.
void JniShutdownNativeCallerCheck();

// Finds the method using JNI semantics and initializes any classes.
template <bool kEnableIndexIds>
jmethodID FindMethodID(const ScopedObjectAccess& soa,
                       jclass jni_class,
                       const char* name,
                       const char* sig,
                       bool is_static,
                       void* caller_address) REQUIRES_SHARED(Locks::mutator_lock_);

// Finds the field using JNI semantics and initializes any classes.
template <bool kEnableIndexIds>
jfieldID FindFieldID(const ScopedObjectAccess& soa,
                     jclass jni_class,
                     const char* name,
                     const char* sig,
                     bool is_static,
                     void* caller_address) REQUIRES_SHARED(Locks::mutator_lock_);

// Finds the method using JNI semantics and initializes any classes. Does not encode the method in a
// JNI id
ArtMethod* FindMethodJNI(const ScopedObjectAccess& soa,
                         jclass java_class,
                         const char* name,
                         const char* sig,
                         bool is_static,
                         void* caller_address) REQUIRES_SHARED(Locks::mutator_lock_);

// Finds the field using JNI semantics and initializes any classes. Does not encode the method in a
// JNI id.
std::pair<ObjPtr<mirror::Class>, ArtField*> FindFieldJNI(
    const ScopedObjectAccess& soa,
    jclass java_class,
    const char* name,
    const char* sig,
    bool is_static,
    void* caller_address) REQUIRES_SHARED(Locks::mutator_lock_);

EXPORT std::pair<ObjPtr<mirror::Class>, ArtField*> DecodeArtFieldInternal(
    jfieldID fid, ObjPtr<mirror::Class> klass)
    REQUIRES_SHARED(Locks::mutator_lock_);
EXPORT jfieldID EncodeArtFieldInternal(ObjPtr<mirror::Class> declaring_class, ArtField* field)
    REQUIRES_SHARED(Locks::mutator_lock_);

namespace jni {

// Direct JNI Static Field ID Pointer Encoding
//
// When `jfield_id_change` flag is enabled, we optimize JNI static field accesses by
// directly encoding the memory address of the static field in the jfieldID pointer
// itself, bypassing the O(N) DecodeArtField lookup.
//
// To distinguish direct pointers from standard Index/Offset IDs, we use tags:
//
// - On 64-bit:
//   - Bit 55 is `kDirectPointerTag` (0x0080000000000000ULL). If set, this indicates
//     the jfieldID is a direct pointer. We use bit 55 instead of bit 63 to avoid
//     conflicting with AArch64 hardware pointer tagging (TBI/MTE) which utilizes the
//     top byte (bits 56-63) of pointers. Since user-space addresses are at most 48-bit,
//     bits 48-55 are guaranteed to be 0 for all standard pointers, preventing collisions.
//   - Bit 54 is `kVolatilePointerTag` (0x0040000000000000ULL). If set (along with the
//     direct tag), it indicates that the field is volatile, prompting JNI fast-path
//     accessors to use atomic operations.
//
// - On 32-bit:
//   - The lowest 2 bits are `kDirectPointerTag` (tag value 3, binary 11). If they are 11,
//     this indicates the jfieldID is a direct pointer. This requires the static field's
//     physical address to be 4-byte aligned (which may not be the case for byte,
//     boolean, short, or char fields, causing them to fall back to standard JNI encoding).
//   - Bit 31 is `kVolatilePointerTag` (0x80000000). If set, it indicates the field is volatile,
//     requiring atomic operations. This requires the static field's physical address to
//     be below 2GB so that bit 31 is naturally 0.
#ifdef __LP64__
constexpr uintptr_t kDirectPointerTag = 1ULL << 55;
constexpr uintptr_t kVolatilePointerTag = 1ULL << 54;
#else
constexpr uintptr_t kDirectPointerTag = 3;             // low bits 11
constexpr uintptr_t kVolatilePointerTag = 1ULL << 31;  // Bit 31 for volatile
#endif


static inline bool IsDirectFieldPointer(jfieldID fid) {
  return (reinterpret_cast<uintptr_t>(fid) & kDirectPointerTag) == kDirectPointerTag;
}

static inline bool IsDirectFieldPointerVolatile(jfieldID fid) {
  return (reinterpret_cast<uintptr_t>(fid) & kVolatilePointerTag) != 0;
}

static inline uintptr_t DecodeDirectFieldPointer(jfieldID fid) {
  return reinterpret_cast<uintptr_t>(fid) & ~kDirectPointerTag & ~kVolatilePointerTag;
}

constexpr uintptr_t kOffsetIdTag = 2;       // binary 010
constexpr uintptr_t kOffsetIdMask = 3;      // binary 011 (checks lowest 2 bits)
constexpr uintptr_t kOffsetShift = 3;       // shift by 3 to leave 3 bits
constexpr uintptr_t kVolatileBitMask = 4;   // binary 100 (Bit 2)

static inline bool IsOffsetId(jfieldID fid) {
  return (reinterpret_cast<uintptr_t>(fid) & kOffsetIdMask) == kOffsetIdTag;
}

static inline bool IsVolatileOffsetId(jfieldID fid) {
  DCHECK(IsOffsetId(fid));
  return (reinterpret_cast<uintptr_t>(fid) & kVolatileBitMask) != 0;
}

static inline jfieldID EncodeOffsetId(uint32_t offset, bool is_volatile) {
  uintptr_t val = (static_cast<uintptr_t>(offset) << kOffsetShift) |
                  (is_volatile ? kVolatileBitMask : 0) |
                  kOffsetIdTag;
  return reinterpret_cast<jfieldID>(val);
}

static inline uint32_t DecodeOffsetId(jfieldID fid) {
  DCHECK(IsOffsetId(fid));
  return reinterpret_cast<uintptr_t>(fid) >> kOffsetShift;
}

// We want to maintain a branchless fast-path for performance reasons. The JniIdManager is the
// ultimate source of truth for how the IDs are handed out but we inline the normal non-index cases
// here.

template <bool kEnableIndexIds>
ALWAYS_INLINE
static bool IsIndexId(jmethodID mid) {
  return kEnableIndexIds && ((reinterpret_cast<uintptr_t>(mid) & JniIdManager::kFlagMask) == 1);
}

// We check !IsDirectFieldPointer(fid) because on 64-bit, a direct pointer (bit 63 set)
// can naturally have an address where (addr & kFlagMask) == 1, which would make it collide
// with the IsIndexId check.
template <bool kEnableIndexIds>
ALWAYS_INLINE
static bool IsIndexId(jfieldID fid) {
  return kEnableIndexIds &&
         ((reinterpret_cast<uintptr_t>(fid) & JniIdManager::kFlagMask) == 1) &&
         !IsDirectFieldPointer(fid);
}

template <bool kEnableIndexIds = true>
ALWAYS_INLINE
static inline std::pair<ObjPtr<mirror::Class>, ArtField*> DecodeArtField(
    jfieldID fid, ObjPtr<mirror::Class> klass)
    REQUIRES_SHARED(Locks::mutator_lock_) {
  if (IsIndexId<kEnableIndexIds>(fid)) {
    return Runtime::Current()->GetJniIdManager()->DecodeFieldId(fid);
  } else {
    return DecodeArtFieldInternal(fid, klass);
  }
}

template <bool kEnableIndexIds = true>
ALWAYS_INLINE
static inline jfieldID EncodeArtField(ObjPtr<mirror::Class> declaring_class, ArtField* field)
    REQUIRES_SHARED(Locks::mutator_lock_)  {
  if (kEnableIndexIds && field != nullptr && !declaring_class->HasFieldIdOrMethodId()) {
    switch (Runtime::Current()->GetJniIdType()) {
      case JniIdType::kIndices: {
        StackHandleScope<1> hs(Thread::Current());
        return Runtime::Current()->GetJniIdManager()->EncodeFieldId(
            hs.NewHandle(declaring_class), field);
      }
      case JniIdType::kSwapablePointer:
        declaring_class->SetHasFieldIdOrMethodId();
        break;
      case JniIdType::kPointer:
        break;
    }
  }
  return EncodeArtFieldInternal(declaring_class, field);
}

template <bool kEnableIndexIds = true>
ALWAYS_INLINE
static inline jmethodID EncodeArtMethod(ArtMethod* art_method)
    REQUIRES_SHARED(Locks::mutator_lock_) {
  if (kEnableIndexIds &&
      art_method != nullptr &&
      !art_method->GetDeclaringClass()->HasFieldIdOrMethodId()) {
    switch (Runtime::Current()->GetJniIdType()) {
      case JniIdType::kIndices:
        return Runtime::Current()->GetJniIdManager()->EncodeMethodId(art_method);
      case JniIdType::kSwapablePointer:
        art_method->GetDeclaringClass()->SetHasFieldIdOrMethodId();
        break;
      case JniIdType::kPointer:
        break;
    }
  }

  if (art_method == nullptr ||
      !art_method->IsCopied() ||
      art_method->IsDefaultConflicting()) {
    return reinterpret_cast<jmethodID>(art_method);
  }

  return reinterpret_cast<jmethodID>(art_method->GetCanonicalMethod());
}

template <bool kEnableIndexIds = true>
ALWAYS_INLINE
static inline ArtMethod* DecodeArtMethod(jmethodID method_id) {
  if (IsIndexId<kEnableIndexIds>(method_id)) {
    return Runtime::Current()->GetJniIdManager()->DecodeMethodId(method_id);
  } else {
    return reinterpret_cast<ArtMethod*>(method_id);
  }
}

EXPORT bool CanEncodeAsDirectFieldPointer(ObjPtr<mirror::Class> declaring_class, ArtField* field)
    REQUIRES_SHARED(Locks::mutator_lock_);

}  // namespace jni
}  // namespace art

std::ostream& operator<<(std::ostream& os, const jobjectRefType& rhs);

#endif  // ART_RUNTIME_JNI_JNI_INTERNAL_H_
