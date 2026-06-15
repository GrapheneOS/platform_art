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

#ifndef ART_RUNTIME_ART_FIELD_INL_H_
#define ART_RUNTIME_ART_FIELD_INL_H_

#include "art_field.h"

#include <android-base/logging.h>

#include "base/sdk_version.h"
#include "class_linker-inl.h"
#include "class_root.h"
#include "dex/dex_file-inl.h"
#include "dex/modifiers.h"
#include "dex/primitive.h"
#include "gc/accounting/card_table-inl.h"
#include "gc_root-inl.h"
#include "jvalue.h"
#include "mirror/dex_cache-inl.h"
#include "mirror/object-inl.h"
#include "obj_ptr-inl.h"
#include "thread-current-inl.h"
#include "well_known_classes.h"

namespace art HIDDEN {

inline bool ArtField::IsProxyField(ObjPtr<mirror::Class> declaring_class) {
  // No read barrier needed, we're reading the constant declaring class only to read
  // the constant proxy flag. See ReadBarrierOption.
  return declaring_class->IsProxyClass<kVerifyNone>();
}

// We are only ever allowed to set our own final fields
inline bool ArtField::CanBeChangedBy(ObjPtr<mirror::Class> declaring_class, ArtMethod* method) {
  ObjPtr<mirror::Class> referring_class(method->GetDeclaringClass());
  return !IsFinal() || (declaring_class == referring_class);
}

template<ReadBarrierOption kReadBarrierOption>
inline ObjPtr<mirror::Class> ArtField::GetDeclaringClass() {
  GcRootSource gc_root_source(this);
  ObjPtr<mirror::Class> result = declaring_class_.Read<kReadBarrierOption>(&gc_root_source);
  DCHECK(result != nullptr);
  DCHECK(result->IsIdxLoaded() || result->IsErroneous()) << result->GetStatus();
  return result;
}

inline void ArtField::SetDeclaringClass(ObjPtr<mirror::Class> new_declaring_class) {
  declaring_class_ = GcRoot<mirror::Class>(new_declaring_class);
}

template<typename RootVisitorType>
void ArtField::VisitArrayRoots(RootVisitorType& visitor,
                               uint8_t* start_boundary,
                               uint8_t* end_boundary,
                               LengthPrefixedArray<ArtField>* array) {
  DCHECK_LE(start_boundary, end_boundary);
  DCHECK_NE(array->size(), 0u);
  ArtField* first_field = &array->At(0);
  end_boundary = std::min(end_boundary, reinterpret_cast<uint8_t*>(first_field + array->size()));
  static constexpr size_t kFieldSize = sizeof(ArtField);
  // Confirm the assumption that ArtField size is power of two. It's important
  // as we assume so below (RoundUp).
  static_assert(IsPowerOfTwo(kFieldSize));
  uint8_t* declaring_class =
      reinterpret_cast<uint8_t*>(first_field) + DeclaringClassOffset().Int32Value();
  // Jump to the first class to visit.
  if (declaring_class < start_boundary) {
    declaring_class += RoundUp(start_boundary - declaring_class, kFieldSize);
  }
  while (declaring_class < end_boundary) {
    visitor.VisitRootIfNonNull(
        reinterpret_cast<mirror::CompressedReference<mirror::Object>*>(declaring_class));
    declaring_class += kFieldSize;
  }
}

inline MemberOffset ArtField::GetOffsetDuringLinking(ObjPtr<mirror::Class> declaring_class) {
  DCHECK(declaring_class->IsLoaded() || declaring_class->IsErroneous());
  return MemberOffset(offset_);
}

inline uint32_t ArtField::Get32(ObjPtr<mirror::Class> declaring_class,
                                ObjPtr<mirror::Object> object) {
  DCHECK(object != nullptr) << PrettyField(declaring_class);
  DCHECK(!IsStatic() || (object == declaring_class) || !Runtime::Current()->IsStarted());
  if (UNLIKELY(IsVolatile())) {
    return object->GetField32Volatile(GetOffset());
  }
  return object->GetField32(GetOffset());
}

template <bool kTransactionActive>
inline void ArtField::Set32(ObjPtr<mirror::Class> declaring_class,
                            ObjPtr<mirror::Object> object,
                            uint32_t new_value) {
  DCHECK(object != nullptr) << PrettyField(declaring_class);
  DCHECK(!IsStatic() || (object == declaring_class) || !Runtime::Current()->IsStarted());
  if (UNLIKELY(IsVolatile())) {
    object->SetField32Volatile<kTransactionActive>(GetOffset(), new_value);
  } else {
    object->SetField32<kTransactionActive>(GetOffset(), new_value);
  }
}

inline uint64_t ArtField::Get64(ObjPtr<mirror::Class> declaring_class,
                                ObjPtr<mirror::Object> object) {
  DCHECK(object != nullptr) << PrettyField(declaring_class);
  DCHECK(!IsStatic() || (object == declaring_class) || !Runtime::Current()->IsStarted());
  if (UNLIKELY(IsVolatile())) {
    return object->GetField64Volatile(GetOffset());
  }
  return object->GetField64(GetOffset());
}

template <bool kTransactionActive>
inline void ArtField::Set64(ObjPtr<mirror::Class> declaring_class,
                            ObjPtr<mirror::Object> object,
                            uint64_t new_value) {
  DCHECK(object != nullptr) << PrettyField(declaring_class);
  DCHECK(!IsStatic() || (object == declaring_class) || !Runtime::Current()->IsStarted());
  if (UNLIKELY(IsVolatile())) {
    object->SetField64Volatile<kTransactionActive>(GetOffset(), new_value);
  } else {
    object->SetField64<kTransactionActive>(GetOffset(), new_value);
  }
}

template <class MirrorType, ReadBarrierOption kReadBarrierOption>
inline ObjPtr<MirrorType> ArtField::GetObj(ObjPtr<mirror::Class> declaring_class,
                                           ObjPtr<mirror::Object> object) {
  DCHECK(object != nullptr) << PrettyField(declaring_class);
  DCHECK(!IsStatic() || (object == declaring_class) || !Runtime::Current()->IsStarted());
  if (UNLIKELY(IsVolatile())) {
    return object->GetFieldObjectVolatile<MirrorType, kDefaultVerifyFlags, kReadBarrierOption>(
        GetOffset());
  }
  return object->GetFieldObject<MirrorType, kDefaultVerifyFlags, kReadBarrierOption>(GetOffset());
}

template <bool kTransactionActive>
inline void ArtField::SetObj(ObjPtr<mirror::Class> declaring_class,
                             ObjPtr<mirror::Object> object,
                             ObjPtr<mirror::Object> new_value) {
  DCHECK(object != nullptr) << PrettyField(declaring_class);
  DCHECK(!IsStatic() || (object == declaring_class) || !Runtime::Current()->IsStarted());
  if (UNLIKELY(IsVolatile())) {
    object->SetFieldObjectVolatile<kTransactionActive>(GetOffset(), new_value);
  } else {
    object->SetFieldObject<kTransactionActive>(GetOffset(), new_value);
  }
}

#define FIELD_GET(declaring_class, object, type)                                            \
  DCHECK_EQ(Primitive::kPrim##type, GetTypeAsPrimitiveType(declaring_class))                \
      << PrettyField(declaring_class);                                                      \
  DCHECK((object) != nullptr) << PrettyField(declaring_class);                              \
  DCHECK(!IsStatic() || ((object) == declaring_class) || !Runtime::Current()->IsStarted()); \
  if (UNLIKELY(IsVolatile())) {                                                             \
    return (object)->GetField##type##Volatile(GetOffset());                                 \
  }                                                                                         \
  return (object)->GetField##type(GetOffset());

#define FIELD_SET(declaring_class, object, type, value)                                     \
  DCHECK((object) != nullptr) << PrettyField(declaring_class);                              \
  DCHECK(!IsStatic() || ((object) == declaring_class) || !Runtime::Current()->IsStarted()); \
  if (UNLIKELY(IsVolatile())) {                                                             \
    (object)->SetField##type##Volatile<kTransactionActive>(GetOffset(), value);             \
  } else {                                                                                  \
    (object)->SetField##type<kTransactionActive>(GetOffset(), value);                       \
  }

inline uint8_t ArtField::GetBoolean(ObjPtr<mirror::Class> declaring_class,
                                    ObjPtr<mirror::Object> object) {
  FIELD_GET(declaring_class, object, Boolean);
}

template <bool kTransactionActive>
inline void ArtField::SetBoolean(ObjPtr<mirror::Class> declaring_class,
                                 ObjPtr<mirror::Object> object,
                                 uint8_t z) {
  if (kIsDebugBuild) {
    // For simplicity, this method is being called by the compiler entrypoint for
    // both boolean and byte fields.
    Primitive::Type type = GetTypeAsPrimitiveType(declaring_class);
    DCHECK(type == Primitive::kPrimBoolean || type == Primitive::kPrimByte)
        << PrettyField(declaring_class);
  }
  FIELD_SET(declaring_class, object, Boolean, z);
}

inline int8_t ArtField::GetByte(ObjPtr<mirror::Class> declaring_class,
                                ObjPtr<mirror::Object> object) {
  FIELD_GET(declaring_class, object, Byte);
}

template <bool kTransactionActive>
inline void ArtField::SetByte(ObjPtr<mirror::Class> declaring_class,
                              ObjPtr<mirror::Object> object,
                              int8_t b) {
  DCHECK_EQ(Primitive::kPrimByte, GetTypeAsPrimitiveType(declaring_class))
      << PrettyField(declaring_class);
  FIELD_SET(declaring_class, object, Byte, b);
}

inline uint16_t ArtField::GetChar(ObjPtr<mirror::Class> declaring_class,
                                  ObjPtr<mirror::Object> object) {
  FIELD_GET(declaring_class, object, Char);
}

inline uint16_t ArtField::GetCharacter(ObjPtr<mirror::Class> declaring_class,
                                       ObjPtr<mirror::Object> object) {
  return GetChar(declaring_class, object);
}

template <bool kTransactionActive>
inline void ArtField::SetChar(ObjPtr<mirror::Class> declaring_class,
                              ObjPtr<mirror::Object> object,
                              uint16_t c) {
  if (kIsDebugBuild) {
    // For simplicity, this method is being called by the compiler entrypoint for
    // both char and short fields.
    Primitive::Type type = GetTypeAsPrimitiveType(declaring_class);
    DCHECK(type == Primitive::kPrimChar || type == Primitive::kPrimShort)
        << PrettyField(declaring_class);
  }
  FIELD_SET(declaring_class, object, Char, c);
}

inline int16_t ArtField::GetShort(ObjPtr<mirror::Class> declaring_class,
                                  ObjPtr<mirror::Object> object) {
  FIELD_GET(declaring_class, object, Short);
}

template <bool kTransactionActive>
inline void ArtField::SetShort(ObjPtr<mirror::Class> declaring_class,
                               ObjPtr<mirror::Object> object,
                               int16_t s) {
  DCHECK_EQ(Primitive::kPrimShort, GetTypeAsPrimitiveType(declaring_class))
      << PrettyField(declaring_class);
  FIELD_SET(declaring_class, object, Short, s);
}

#undef FIELD_GET
#undef FIELD_SET

inline int32_t ArtField::GetInt(ObjPtr<mirror::Class> declaring_class,
                                ObjPtr<mirror::Object> object) {
  if (kIsDebugBuild) {
    // For simplicity, this method is being called by the compiler entrypoint for
    // both int and float fields.
    Primitive::Type type = GetTypeAsPrimitiveType(declaring_class);
    CHECK(type == Primitive::kPrimInt || type == Primitive::kPrimFloat)
        << PrettyField(declaring_class);
  }
  return Get32(declaring_class, object);
}

inline int32_t ArtField::GetInteger(ObjPtr<mirror::Class> declaring_class,
                                    ObjPtr<mirror::Object> object) {
  return GetInt(declaring_class, object);
}

template <bool kTransactionActive>
inline void ArtField::SetInt(ObjPtr<mirror::Class> declaring_class,
                             ObjPtr<mirror::Object> object,
                             int32_t i) {
  if (kIsDebugBuild) {
    // For simplicity, this method is being called by the compiler entrypoint for
    // both int and float fields.
    Primitive::Type type = GetTypeAsPrimitiveType(declaring_class);
    CHECK(type == Primitive::kPrimInt || type == Primitive::kPrimFloat)
        << PrettyField(declaring_class);
  }
  Set32<kTransactionActive>(declaring_class, object, i);
}

inline int64_t ArtField::GetLong(ObjPtr<mirror::Class> declaring_class,
                                 ObjPtr<mirror::Object> object) {
  if (kIsDebugBuild) {
    // For simplicity, this method is being called by the compiler entrypoint for
    // both long and double fields.
    Primitive::Type type = GetTypeAsPrimitiveType(declaring_class);
    CHECK(type == Primitive::kPrimLong || type == Primitive::kPrimDouble)
        << PrettyField(declaring_class);
  }
  return Get64(declaring_class, object);
}

template <bool kTransactionActive>
inline void ArtField::SetLong(ObjPtr<mirror::Class> declaring_class,
                              ObjPtr<mirror::Object> object,
                              int64_t j) {
  if (kIsDebugBuild) {
    // For simplicity, this method is being called by the compiler entrypoint for
    // both long and double fields.
    Primitive::Type type = GetTypeAsPrimitiveType(declaring_class);
    CHECK(type == Primitive::kPrimLong || type == Primitive::kPrimDouble)
        << PrettyField(declaring_class);
  }
  Set64<kTransactionActive>(declaring_class, object, j);
}

inline float ArtField::GetFloat(ObjPtr<mirror::Class> declaring_class,
                                ObjPtr<mirror::Object> object) {
  DCHECK_EQ(Primitive::kPrimFloat, GetTypeAsPrimitiveType(declaring_class))
      << PrettyField(declaring_class);
  JValue bits;
  bits.SetI(Get32(declaring_class, object));
  return bits.GetF();
}

template <bool kTransactionActive>
inline void ArtField::SetFloat(ObjPtr<mirror::Class> declaring_class,
                               ObjPtr<mirror::Object> object,
                               float f) {
  DCHECK_EQ(Primitive::kPrimFloat, GetTypeAsPrimitiveType(declaring_class))
      << PrettyField(declaring_class);
  JValue bits;
  bits.SetF(f);
  Set32<kTransactionActive>(declaring_class, object, bits.GetI());
}

inline double ArtField::GetDouble(ObjPtr<mirror::Class> declaring_class,
                                  ObjPtr<mirror::Object> object) {
  DCHECK_EQ(Primitive::kPrimDouble, GetTypeAsPrimitiveType(declaring_class))
      << PrettyField(declaring_class);
  JValue bits;
  bits.SetJ(Get64(declaring_class, object));
  return bits.GetD();
}

template <bool kTransactionActive>
inline void ArtField::SetDouble(ObjPtr<mirror::Class> declaring_class,
                                ObjPtr<mirror::Object> object,
                                double d) {
  DCHECK_EQ(Primitive::kPrimDouble, GetTypeAsPrimitiveType(declaring_class))
      << PrettyField(declaring_class);
  JValue bits;
  bits.SetD(d);
  Set64<kTransactionActive>(declaring_class, object, bits.GetJ());
}

template <ReadBarrierOption kReadBarrierOption>
inline ObjPtr<mirror::Object> ArtField::GetObject(ObjPtr<mirror::Class> declaring_class,
                                                  ObjPtr<mirror::Object> object) {
  DCHECK_EQ(Primitive::kPrimNot, GetTypeAsPrimitiveType(declaring_class))
      << PrettyField(declaring_class);
  return GetObj<mirror::Object, kReadBarrierOption>(declaring_class, object);
}

template <bool kTransactionActive>
inline void ArtField::SetObject(ObjPtr<mirror::Class> declaring_class,
                                ObjPtr<mirror::Object> object,
                                ObjPtr<mirror::Object> l) {
  DCHECK_EQ(Primitive::kPrimNot, GetTypeAsPrimitiveType(declaring_class))
      << PrettyField(declaring_class);
  SetObj<kTransactionActive>(declaring_class, object, l);
}

inline uint32_t ArtField::GetDexFieldIndex(ObjPtr<mirror::Class> declaring_class) {
  ArtField* fields_start = &declaring_class->GetFieldsPtrUnchecked()->At(0);
  // Proxy classes have synthetic fields ("interfaces" and "throws") without real
  // dex field IDs. Return their 0-based array offset within the declared fields.
  if (UNLIKELY(declaring_class->IsProxyClass())) {
    return this - fields_start;
  }
  // Declared fields of a class are stored contiguously in the order of their DEX field index.
  // We can reconstruct the field's DEX index dynamically using the class's first field index
  // plus the offset of this ArtField within the class's fields array, avoiding the need to
  // store field_dex_idx_ on every ArtField instance.
  uint32_t first_field_idx = declaring_class->GetFirstFieldIdx();
  DCHECK_NE(first_field_idx, dex::kDexNoIndex);
  size_t index = this - fields_start;
  return first_field_idx + index;
}

inline const char* ArtField::GetName(ObjPtr<mirror::Class> declaring_class) {
  uint32_t field_index = GetDexFieldIndex(declaring_class);
  if (UNLIKELY(IsProxyField(declaring_class))) {
    DCHECK(IsStatic());
    DCHECK_LT(field_index, 2U);
    return field_index == 0 ? "interfaces" : "throws";
  }
  return GetDexFile(declaring_class)->GetFieldName(field_index);
}

inline std::string_view ArtField::GetNameView(ObjPtr<mirror::Class> declaring_class) {
  uint32_t field_index = GetDexFieldIndex(declaring_class);
  if (UNLIKELY(IsProxyField(declaring_class))) {
    DCHECK(IsStatic());
    DCHECK_LT(field_index, 2U);
    return field_index == 0 ? "interfaces" : "throws";
  }
  return GetDexFile(declaring_class)->GetFieldNameView(field_index);
}

inline const char* ArtField::GetTypeDescriptor(ObjPtr<mirror::Class> declaring_class) {
  uint32_t field_index = GetDexFieldIndex(declaring_class);
  if (UNLIKELY(IsProxyField(declaring_class))) {
    DCHECK(IsStatic());
    DCHECK_LT(field_index, 2U);
    // 0 == Class[] interfaces; 1 == Class[][] throws;
    return field_index == 0 ? "[Ljava/lang/Class;" : "[[Ljava/lang/Class;";
  }
  return GetDexFile(declaring_class)->GetFieldTypeDescriptor(field_index);
}

inline std::string_view ArtField::GetTypeDescriptorView(ObjPtr<mirror::Class> declaring_class) {
  uint32_t field_index = GetDexFieldIndex(declaring_class);
  if (UNLIKELY(IsProxyField(declaring_class))) {
    DCHECK(IsStatic());
    DCHECK_LT(field_index, 2U);
    // 0 == Class[] interfaces; 1 == Class[][] throws;
    return field_index == 0 ? "[Ljava/lang/Class;" : "[[Ljava/lang/Class;";
  }
  return GetDexFile(declaring_class)->GetFieldTypeDescriptorView(field_index);
}

inline Primitive::Type ArtField::GetTypeAsPrimitiveType(ObjPtr<mirror::Class> declaring_class) {
  return Primitive::GetType(GetTypeDescriptor(declaring_class)[0]);
}

inline bool ArtField::IsPrimitiveType(ObjPtr<mirror::Class> declaring_class) {
  return GetTypeAsPrimitiveType(declaring_class) != Primitive::kPrimNot;
}

inline ObjPtr<mirror::Class> ArtField::LookupResolvedType(ObjPtr<mirror::Class> declaring_class) {
  ScopedAssertNoThreadSuspension ants(__FUNCTION__);
  if (UNLIKELY(IsProxyField(declaring_class))) {
    return ProxyFindSystemClass(declaring_class, GetTypeDescriptorView(declaring_class));
  }
  ObjPtr<mirror::Class> type = Runtime::Current()->GetClassLinker()->LookupResolvedType(
      GetDexFile(declaring_class)->GetFieldId(GetDexFieldIndex(declaring_class)).type_idx_,
      declaring_class);
  DCHECK(!Thread::Current()->IsExceptionPending());
  return type;
}

inline ObjPtr<mirror::Class> ArtField::ResolveType(ObjPtr<mirror::Class> declaring_class) {
  if (UNLIKELY(IsProxyField(declaring_class))) {
    return ProxyFindSystemClass(declaring_class, GetTypeDescriptorView(declaring_class));
  }
  ObjPtr<mirror::Class> type = Runtime::Current()->GetClassLinker()->ResolveType(
      GetDexFile(declaring_class)->GetFieldId(GetDexFieldIndex(declaring_class)).type_idx_,
      declaring_class);
  DCHECK_EQ(type == nullptr, Thread::Current()->IsExceptionPending());
  return type;
}

inline size_t ArtField::FieldSize(ObjPtr<mirror::Class> declaring_class) {
  return Primitive::ComponentSize(GetTypeAsPrimitiveType(declaring_class));
}

template <ReadBarrierOption kReadBarrierOption>
inline ObjPtr<mirror::DexCache> ArtField::GetDexCache(ObjPtr<mirror::Class> declaring_class) {
  return declaring_class->GetDexCache<kDefaultVerifyFlags, kReadBarrierOption>();
}

inline const DexFile* ArtField::GetDexFile(ObjPtr<mirror::Class> declaring_class) {
  return GetDexCache<kWithoutReadBarrier>(declaring_class)->GetDexFile();
}

inline const char* ArtField::GetDeclaringClassDescriptor(ObjPtr<mirror::Class> declaring_class) {
  DCHECK(!IsProxyField(declaring_class));
  return GetDexFile(declaring_class)->GetFieldDeclaringClassDescriptor(
      GetDexFieldIndex(declaring_class));
}

inline std::string_view ArtField::GetDeclaringClassDescriptorView(
    ObjPtr<mirror::Class> declaring_class) {
  DCHECK(!IsProxyField(declaring_class));
  return GetDexFile(declaring_class)->GetFieldDeclaringClassDescriptorView(
      GetDexFieldIndex(declaring_class));
}

inline ObjPtr<mirror::String> ArtField::ResolveNameString(ObjPtr<mirror::Class> declaring_class) {
  uint32_t dex_field_index = GetDexFieldIndex(declaring_class);
  CHECK_NE(dex_field_index, dex::kDexNoIndex);
  const dex::FieldId& field_id = GetDexFile(declaring_class)->GetFieldId(dex_field_index);
  Thread* self = Thread::Current();
  StackHandleScope<1> hs(self);
  Handle<mirror::DexCache> dex_cache(hs.NewHandle(GetDexCache(declaring_class)));
  return Runtime::Current()->GetClassLinker()->ResolveString(field_id.name_idx_, dex_cache);
}

// If kExactOffset is true then we only find the matching offset, not the field containing the
// offset.
template <bool kExactOffset>
static inline ArtField* FindFieldWithOffset(ObjPtr<mirror::Class> klass,
                                            const IterationRange<StrideIterator<ArtField>>& fields,
                                            uint32_t field_offset,
                                            bool is_static) REQUIRES_SHARED(Locks::mutator_lock_) {
  for (ArtField& field : fields) {
    if (!field.IsValid()) {
      continue;
    }
    if (field.IsStatic() == is_static) {
      if (kExactOffset && field.GetOffset().Uint32Value() == field_offset) {
        return &field;
      }
      const uint32_t offset = field.GetOffset().Uint32Value();
      Primitive::Type type = field.GetTypeAsPrimitiveType(klass);
      const size_t field_size = Primitive::ComponentSize(type);
      DCHECK_GT(field_size, 0u);
      if (offset <= field_offset && field_offset < offset + field_size) {
        return &field;
      }
    }
  }
  return nullptr;
}

template <bool kExactOffset, VerifyObjectFlags kVerifyFlags, ReadBarrierOption kReadBarrierOption>
inline std::pair<ObjPtr<mirror::Class>, ArtField*> ArtField::FindInstanceFieldWithOffset(
    ObjPtr<mirror::Class> klass,
    uint32_t field_offset) {
  DCHECK(klass != nullptr);
  ArtField* field = FindFieldWithOffset<kExactOffset>(
      klass, klass->GetFields(), field_offset, /* is_static= */ false);
  if (field != nullptr) {
    return std::make_pair(klass, field);
  }
  // We did not find field in the class: look into superclass.
  ObjPtr<mirror::Class> super_class = klass->GetSuperClass<kVerifyFlags, kReadBarrierOption>();
  return (super_class != nullptr)
      ? FindInstanceFieldWithOffset<kExactOffset, kVerifyFlags, kReadBarrierOption>(
          super_class, field_offset) :
      std::make_pair(nullptr, nullptr);
}

template <bool kExactOffset>
inline std::pair<ObjPtr<mirror::Class>, ArtField*> ArtField::FindStaticFieldWithOffset(
    ObjPtr<mirror::Class> klass,
    uint32_t field_offset) {
  DCHECK(klass != nullptr);
  ArtField* f = FindFieldWithOffset<kExactOffset>(
      klass, klass->GetFields(), field_offset, /* is_static= */ true);
  return std::make_pair(f != nullptr ? klass : nullptr, f);
}

inline ObjPtr<mirror::ClassLoader> ArtField::GetClassLoader(ObjPtr<mirror::Class> declaring_class) {
  return declaring_class->GetClassLoader();
}

inline void ArtField::SetMonotonicField() {
  DCHECK_EQ(access_flags_ & kAccMonotonic, 0u);
  DCHECK(IsFinal());
  uint32_t new_access_flags = access_flags_ | kAccMonotonic;
  SetAccessFlags(new_access_flags);
}

inline void ArtField::SetStableField() {
  DCHECK_EQ(access_flags_ & kAccStable, 0u);
  uint32_t new_access_flags = access_flags_ | kAccStable;
  SetAccessFlags(new_access_flags);
}

inline bool ArtField::IsWriteProtected(ObjPtr<mirror::Class> declaring_class) {
  if (this == WellKnownClasses::java_lang_System_in ||
      this == WellKnownClasses::java_lang_System_out ||
      this == WellKnownClasses::java_lang_System_err) {
    return true;
  }
  // TODO(b/423809429): some `static final` fields defined in android.os.Build and
  // android.os.Build$VERSION are overwritten for App Compat reasons on dogfood builds.
  // Once these fields are no longer modified checks below could be removed altogether as released
  // Android versions should not modify these fields.
  if (IsStatic() && IsFinal()) {
    if (!declaring_class->IsBootStrapClassLoaded()) {
      return false;
    }
    if (declaring_class->DescriptorEquals("Landroid/os/Build;") ||
        declaring_class->DescriptorEquals("Landroid/os/Build$VERSION;")) {
      return true;
    }
  }
  return false;
}

inline bool ArtField::IsUnmodifiable(ObjPtr<mirror::Class> declaring_class, auto&& get_field_type) {
  if (!IsFinal()) {
    return false;
  }

  DCHECK(declaring_class != nullptr);

  // Write-protected fields are `static final`, but can be modified nevertheless.
  if (IsWriteProtected(declaring_class)) {
    return false;
  }

  if (IsMonotonic()) {
    return true;
  }

  // Before and on Android B any field could be overwritten using reflection with final fields in
  // record classes being the only exception. For compatibility purposes allow apps targeting B
  // or an older release to overwrite such fields.
  uint32_t target_sdk_version = Runtime::Current()->GetTargetSdkVersion();
  if (IsSdkVersionSetAndAtMost(target_sdk_version, SdkVersion::kB)) {
    return false;
  }

  // `static final` fields with declared VarHandle, MethodHandle, Atomic*FieldUpdater or Unsafe
  // types are unmodifiable on apps targeting C or higher.
  if (IsStatic()) {
    ObjPtr<mirror::Class> field_type = get_field_type();
    DCHECK(field_type != nullptr);
    if (field_type->IsBootStrapClassLoaded()) {
      // These classes are abstract and exact implementations are exposed neither to apps
      // nor in the platform, hence plain comparison instead of subtype checks.
      if (field_type == GetClassRoot(ClassRoot::kJavaLangInvokeMethodHandle) ||
          field_type == GetClassRoot(ClassRoot::kJavaLangInvokeVarHandle) ||
          field_type == WellKnownClasses::ToClass(
              WellKnownClasses::java_util_concurrent_atomic_AIFU) ||
          field_type == WellKnownClasses::ToClass(
              WellKnownClasses::java_util_concurrent_atomic_ALFU) ||
          field_type == WellKnownClasses::ToClass(
              WellKnownClasses::java_util_concurrent_atomic_ARFU) ||
          // Unsafe classes are final and there is only one instance of them.
          field_type == WellKnownClasses::ToClass(
              WellKnownClasses::jdk_internal_misc_Unsafe) ||
          field_type == WellKnownClasses::ToClass(
              WellKnownClasses::sun_misc_Unsafe)) {
        return true;
      }
    }
  }

  // Make sure that OEMs code in bootclasspath won't be affected after ART module update.
  uint32_t sdk_version = Runtime::Current()->GetSdkVersion();
  if (IsSdkVersionSetAndAtMost(sdk_version, SdkVersion::kB)) {
    return false;
  }

  // static final fields can't be modified once initialized.
  return IsStatic();
}

}  // namespace art

#endif  // ART_RUNTIME_ART_FIELD_INL_H_
