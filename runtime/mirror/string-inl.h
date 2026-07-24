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
#ifndef ART_RUNTIME_MIRROR_STRING_INL_H_
#define ART_RUNTIME_MIRROR_STRING_INL_H_

#include "android-base/endian.h"
#include "android-base/stringprintf.h"
#include "class-inl.h"
#include "common_throws.h"
#include "dex/utf.h"
#include "runtime_globals.h"
#include "stdint.h"
#include "string.h"

namespace art HIDDEN {
namespace mirror {

inline uint32_t String::ClassSize(PointerSize pointer_size) {
#ifdef USE_D8_DESUGAR
  // Two lambdas in CharSequence:
  //   lambda$chars$0$CharSequence
  //   lambda$codePoints$1$CharSequence
  // which were virtual functions in standalone desugar, becomes
  // direct functions with D8 desugaring.
  uint32_t vtable_entries = Object::kVTableLength + 73;
#else
  uint32_t vtable_entries = Object::kVTableLength + 75;
#endif
  return Class::ComputeClassSize(true, vtable_entries, 3, 0, 0, 1, 3, 0, pointer_size);
}

inline uint16_t String::CharAt(int32_t index) {
  int32_t count = GetLength();
  if (UNLIKELY((index < 0) || (index >= count))) {
    ThrowStringIndexOutOfBoundsException(index, count);
    return 0;
  }
  if (IsCompressed()) {
    return GetValueCompressed()[index];
  } else {
    return GetValue()[index];
  }
}

template <typename MemoryType>
int32_t String::FastIndexOf(MemoryType* chars, int32_t ch, int32_t start) {
  const MemoryType* p = chars + start;
  const MemoryType* end = chars + GetLength();
  while (p < end) {
    if (*p++ == ch) {
      return (p - 1) - chars;
    }
  }
  return -1;
}

template <typename MemoryType>
int32_t String::LastIndexOf(MemoryType* chars, int32_t ch, int32_t from_index) {
  DCHECK_LT(from_index, GetLength());
  const MemoryType* start = chars;
  const MemoryType* p = chars + from_index;
  while (p >= start) {
    if (*p == ch) {
      return p - chars;
    }
    p--;
  }
  return -1;
}

inline int32_t String::ComputeHashCode() {
  uint32_t hash = IsCompressed()
      ? ComputeUtf16Hash(GetValueCompressed(), GetLength())
      : ComputeUtf16Hash(GetValue(), GetLength());
  return static_cast<int32_t>(hash);
}

inline int32_t String::GetHashCode() {
  int32_t result = GetStoredHashCode();
  if (UNLIKELY(result == 0)) {
    result = ComputeAndSetHashCode();
  }
  DCHECK_IMPLIES(result == 0, ComputeHashCode() == 0) << ToModifiedUtf8();
  return result;
}

inline int32_t String::GetModifiedUtf8Length() {
  if (IsCompressed()) {
    return GetLength();
  } else {
    return CountModifiedUtf8BytesInUtf16(GetValue(), GetLength());
  }
}

inline size_t String::CountLeadingAscii(const uint8_t* bytes, size_t length) {
  static_assert(__BYTE_ORDER == __LITTLE_ENDIAN,
                "Using CTZ for a byte index assumes little endian.");
  constexpr uint64_t kHighBit = 0x8080808080808080ULL;
  constexpr uint64_t kLowOne = 0x0101010101010101ULL;
  size_t i = 0;
  // Scan 8 bytes at a time for great performance.
  for (; i + sizeof(uint64_t) <= length; i += sizeof(uint64_t)) {
    uint64_t chunk;
    memcpy(&chunk, bytes + i, sizeof(chunk));
    uint64_t bad = (chunk | (chunk - kLowOne)) & kHighBit;
    if (bad != 0) {
      return i + CTZ(bad) / 8u;
    }
  }
  for (; i < length; ++i) {
    if (!IsASCII(bytes[i])) {
      break;
    }
  }
  return i;
}

template<typename MemoryType>
inline bool String::AllASCII(const MemoryType* chars, const int length) {
  static_assert(std::is_unsigned<MemoryType>::value, "Expecting unsigned MemoryType");
  // 8-bit chars
  if constexpr (sizeof(MemoryType) == 1) {
    // Compact strings exclude NUL from ASCII (see IsASCII).
    const size_t len = static_cast<size_t>(length);
    return CountLeadingAscii(reinterpret_cast<const uint8_t*>(chars), len) == len;
  }
  // 16-bit chars
  for (int i = 0; i < length; ++i) {
    if (!IsASCII(chars[i])) {
      return false;
    }
  }
  return true;
}

inline bool String::DexFileStringAllASCII(const char* chars, const int length) {
  // For strings from the dex file we just need to check that
  // the terminating character is at the right position.
  DCHECK_EQ(AllASCII(reinterpret_cast<const uint8_t*>(chars), length), chars[length] == 0);
  return chars[length] == 0;
}

}  // namespace mirror
}  // namespace art

#endif  // ART_RUNTIME_MIRROR_STRING_INL_H_
