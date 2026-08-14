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

#include "jni_id_manager.h"

#include <algorithm>
#include <cstdint>
#include <type_traits>

#include "android-base/macros.h"
#include "art_field-inl.h"
#include "art_method-inl.h"
#include "base/globals.h"
#include "base/locks.h"
#include "base/mutex.h"
#include "base/pointer_size.h"
#include "class_root-inl.h"
#include "gc/allocation_listener.h"
#include "gc/heap.h"
#include "jni/jni_internal.h"
#include "jni_id_type.h"
#include "mirror/array-inl.h"
#include "mirror/array.h"
#include "mirror/class-alloc-inl.h"
#include "mirror/class-inl.h"
#include "mirror/class.h"
#include "mirror/class_ext-inl.h"
#include "mirror/object-inl.h"
#include "obj_ptr-inl.h"
#include "handle_scope-inl.h"
#include "reflective_handle_scope-inl.h"
#include "reflective_handle_scope.h"
#include "reflective_value_visitor.h"
#include "thread-inl.h"
#include "thread.h"

namespace art HIDDEN {
namespace jni {

constexpr bool kTraceIds = false;

// TODO This whole thing could be done lock & wait free (since we never remove anything from the
// ids list). It's not clear this would be worthwile though.

namespace {

static constexpr size_t IdToIndex(uintptr_t id) {
  return id >> JniIdManager::kNumFlagBits;
}

static constexpr uintptr_t IndexToId(size_t index) {
  return (index << JniIdManager::kNumFlagBits) + 1;
}

static bool CanUseIdArrays(ArtMethod* t) {
  // We cannot use ID arrays from the ClassExt object for obsolete and default conflict methods. The
  // ID arrays hold an ID corresponding to the methods in the methods_list. Obsolete methods aren't
  // in the method list. For default conflicting methods it is difficult to find the class that
  // contains the copied method, so we omit using ID arrays. For Default conflicting methods we
  // cannot use the canonical method because canonicalizing would return a method from one of the
  // interface classes. If we use that method ID and invoke it via the CallNonVirtual JNI interface,
  // it wouldn't throw the expected ICCE.
  return !(t->IsObsolete() || t->IsDefaultConflicting());
}

template <typename ArtType>
ObjPtr<mirror::PointerArray> GetIds(ObjPtr<mirror::Class> k, ArtType* t)
    REQUIRES_SHARED(Locks::mutator_lock_) {
  ObjPtr<mirror::Object> ret;
  if constexpr (std::is_same_v<ArtType, ArtField>) {
    ret = t->IsStatic() ? k->GetStaticFieldIds() : k->GetInstanceFieldIds();
  } else {
    ret = CanUseIdArrays(t) ? k->GetMethodIds() : nullptr;
  }
  DCHECK(ret.IsNull() || ret->IsArrayInstance()) << "Should have bailed out early!";
  if (kIsDebugBuild && !ret.IsNull()) {
    if (kRuntimePointerSize == PointerSize::k32) {
      CHECK(ret->IsIntArray());
    } else {
      CHECK(ret->IsLongArray());
    }
  }
  return down_cast<mirror::PointerArray*>(ret.Ptr());
}

template <typename ArtType>
bool ShouldReturnPointer(ObjPtr<mirror::Class> klass, ArtType* t)
    REQUIRES_SHARED(Locks::mutator_lock_);

template <>
bool ShouldReturnPointer(ObjPtr<mirror::Class> klass, [[maybe_unused]] ArtMethod* t) {
  ObjPtr<mirror::ClassExt> ext(klass->GetExtData());
  if (ext.IsNull()) {
    return true;
  }
  ObjPtr<mirror::Object> arr = ext->GetJMethodIDs();
  return arr.IsNull() || !arr->IsArrayInstance();
}

template<>
bool ShouldReturnPointer(ObjPtr<mirror::Class> klass, ArtField* t) {
  ObjPtr<mirror::ClassExt> ext(klass->GetExtData());
  if (ext.IsNull()) {
    return true;
  }
  ObjPtr<mirror::Object> arr = t->IsStatic() ? ext->GetStaticJFieldIDs()
                                             : ext->GetInstanceJFieldIDs();
  return arr.IsNull() || !arr->IsArrayInstance();
}


// Forces the appropriate id array to be present if possible. Returns true if allocation was
// attempted but failed.
template <typename ArtType>
bool EnsureIdsArray(Thread* self, ObjPtr<mirror::Class> k, ArtType* t)
    REQUIRES_SHARED(Locks::mutator_lock_);

template <>
bool EnsureIdsArray(Thread* self, ObjPtr<mirror::Class> k, ArtField* field) {
  ScopedExceptionStorage ses(self);
  StackHandleScope<1> hs(self);
  Handle<mirror::Class> h_k(hs.NewHandle(k));
  if (Locks::mutator_lock_->IsExclusiveHeld(self)) {
    return false;
  } else {
    // NB This modifies the class to allocate the ClassExt and the ids array.
    field->IsStatic() ? mirror::Class::EnsureStaticFieldIds(h_k)
                      : mirror::Class::EnsureInstanceFieldIds(h_k);
  }
  if (self->IsExceptionPending()) {
    self->AssertPendingOOMException();
    ses.SuppressOldException("Failed to allocate maps for jmethodIDs. ");
    return true;
  }
  return false;
}

template <>
bool EnsureIdsArray(Thread* self, ObjPtr<mirror::Class> k, ArtMethod* method) {
  if (!CanUseIdArrays(method)) {
    if (kTraceIds) {
      LOG(INFO) << "jmethodID for Obsolete / Default conflicting method " << method->PrettyMethod()
                << " requested!";
    }
    // No ids array for obsolete / default conflicting methods. Just do a linear scan.
    return false;
  }
  StackHandleScope<1> hs(self);
  Handle<mirror::Class> h_k(hs.NewHandle(k));
  if (Locks::mutator_lock_->IsExclusiveHeld(self) || !Locks::mutator_lock_->IsSharedHeld(self)) {
    return false;
  } else {
    // NB This modifies the class to allocate the ClassExt and the ids array.
    mirror::Class::EnsureMethodIds(h_k);
  }
  if (self->IsExceptionPending()) {
    self->AssertPendingOOMException();
    return true;
  }
  return false;
}

template <typename ArtType>
size_t GetIdIndex(ObjPtr<mirror::Class> k, ArtType* t, PointerSize pointer_size)
    REQUIRES_SHARED(Locks::mutator_lock_);
template <>
size_t GetIdIndex(ObjPtr<mirror::Class> k, ArtField* f, [[maybe_unused]] PointerSize ptr_size) {
  return f->IsStatic() ? k->GetStaticFieldIdIndex(f) : k->GetInstanceFieldIdIndex(f);
}
template <>
size_t GetIdIndex(ObjPtr<mirror::Class> k, ArtMethod* method, PointerSize pointer_size) {
  return CanUseIdArrays(method) ? k->GetMethodIdIndex(method, pointer_size) : -1;
}

// Calls the relevant PrettyMethod/PrettyField on the input.
template <typename ArtType>
std::string PrettyGeneric(Handle<mirror::Class> declaring_class, ArtType t)
    REQUIRES_SHARED(Locks::mutator_lock_);
template <>
std::string PrettyGeneric([[maybe_unused]] Handle<mirror::Class> declaring_class, ArtMethod* f) {
  return f->PrettyMethod();
}
template <>
std::string PrettyGeneric([[maybe_unused]] Handle<mirror::Class> declaring_class,
                           ReflectiveHandle<ArtMethod> f) {
  return f->PrettyMethod();
}
template <>
std::string PrettyGeneric(Handle<mirror::Class> declaring_class, ArtField* f) {
  return f->PrettyField(declaring_class.Get());
}
template <>
std::string PrettyGeneric(Handle<mirror::Class> declaring_class, ReflectiveHandle<ArtField> f) {
  return f->PrettyField(declaring_class.Get());
}

// Checks if the field or method can use the ID array from class extension.
template <typename ArtType>
bool CanUseIdArrays(ReflectiveHandle<ArtType> t) REQUIRES_SHARED(Locks::mutator_lock_);
template <>
bool CanUseIdArrays([[maybe_unused]] ReflectiveHandle<ArtField> t) {
  return true;
}
template <>
bool CanUseIdArrays(ReflectiveHandle<ArtMethod> t) {
  return CanUseIdArrays(t.Get());
}

// Get the canonical (non-copied) version of the field or method. Only relevant for methods.
template <typename ArtType>
ArtType* Canonicalize(ReflectiveHandle<ArtType> t) REQUIRES_SHARED(Locks::mutator_lock_);
template <>
ArtField* Canonicalize(ReflectiveHandle<ArtField> t) {
  return t.Get();
}
template <>
ArtMethod* Canonicalize(ReflectiveHandle<ArtMethod> t) {
  if (UNLIKELY(t->IsCopied())) {
    return t->GetCanonicalMethod();
  }
  return t.Get();
}

};  // namespace

// We increment the id by (1u << kNumFlagBits) each time to allow us to use the lowest bits as flags.
// This gives us 2**30 unique methods/fields that can be addressed on 32-bit art, which
// should be more than enough.
template <>
uintptr_t JniIdManager::GetNextId<ArtField>(JniIdType type) {
  DCHECK_EQ(type, JniIdType::kIndices);
  uintptr_t res = next_field_id_;
  next_field_id_ += (1u << kNumFlagBits);
  CHECK_GT(next_field_id_, res) << "jfieldID Overflow";
  return res;
}

template <>
uintptr_t JniIdManager::GetNextId<ArtMethod>(JniIdType type) {
  DCHECK_EQ(type, JniIdType::kIndices);
  uintptr_t res = next_method_id_;
  next_method_id_ += (1u << kNumFlagBits);
  CHECK_GT(next_method_id_, res) << "jmethodID Overflow";
  return res;
}

template <>
size_t JniIdManager::GetLinearSearchStartId<ArtField>(
    [[maybe_unused]] ReflectiveHandle<ArtField> t) {
  return deferred_allocation_field_id_start_;
}

template <>
size_t JniIdManager::GetLinearSearchStartId<ArtMethod>(ReflectiveHandle<ArtMethod> m) {
  if (CanUseIdArrays(m)) {
    // If we are searching because we couldn't allocate because of defer allocate scope, then we
    // should only look from deferred_allocation_method_id_start_. Once we exit the deferred scope
    // all these method ids will be updated to the id arrays in the respective ClassExt objects.
    return deferred_allocation_method_id_start_;
  } else {
    // If we cannot use ID arrays, then the method can be anywhere in the list.
    return 1;
  }
}

// TODO need to fix races in here with visitors
template <typename ArtType>
uintptr_t JniIdManager::EncodeGenericId(Handle<mirror::Class> declaring_class,
                                        ReflectiveHandle<ArtType> t) {
  static_assert(std::is_same_v<ArtType, ArtField> || std::is_same_v<ArtType, ArtMethod>,
                "Expected ArtField or ArtMethod");
  Runtime* runtime = Runtime::Current();
  JniIdType id_type = runtime->GetJniIdType();
  DCHECK_NE(id_type, JniIdType::kPointer);
  if (t == nullptr) {
    return 0u;
  }
  Thread* self = Thread::Current();
  ScopedExceptionStorage ses(self);
  StackHandleScope<1> class_hs(self);
  MutableHandle<mirror::Class> h_expected_class = class_hs.NewHandle<mirror::Class>(nullptr);
  DCHECK(!declaring_class.IsNull())
      << "Null declaring class " << PrettyGeneric(declaring_class, t);
  size_t idx = -1;
  bool allocation_failure = false;
  // When we cannot use ID arrays, we just fallback to looking through the list to obtain the ID.
  // These are rare cases so shouldn't be a problem for performance. See CanUseIdArrays for more
  // information.
  if (CanUseIdArrays(t)) {
    idx = GetIdIndex(declaring_class.Get(), Canonicalize(t), kRuntimePointerSize);
    // Here is the earliest point we can suspend.
    allocation_failure = EnsureIdsArray(self, declaring_class.Get(), t.Get());
  }
  if (allocation_failure) {
    self->AssertPendingOOMException();
    ses.SuppressOldException("OOM exception while trying to allocate JNI ids.");
    return 0u;
  } else if (ShouldReturnPointer(declaring_class.Get(), t.Get())) {
    // TODO(mythria): Check why we return a pointer here instead of falling back
    // to the slow path of finding the ID by looping through the ID -> method
    // map. This seem incorrect. For example, if we are in ScopedEnableSuspendAllJniIdQueries
    // scope, we don't allocate ID arrays. We would then incorrectly return a
    // pointer here.
    return std::is_same_v<ArtType, ArtField>
        ? reinterpret_cast<uintptr_t>(EncodeArtField<false>(declaring_class.Get(),
                                                            reinterpret_cast<ArtField*>(t.Get())))
        : reinterpret_cast<uintptr_t>(
              EncodeArtMethod<false>(reinterpret_cast<ArtMethod*>(t.Get())));
  }
  ObjPtr<mirror::PointerArray> ids(GetIds(declaring_class.Get(), t.Get()));
  uintptr_t cur_id = 0;
  if (!ids.IsNull()) {
    DCHECK_GT(ids->GetLength(), static_cast<int32_t>(idx))
        << " is " << PrettyGeneric(declaring_class, t);
    DCHECK_LE(0, static_cast<int32_t>(idx))
        << " is " << PrettyGeneric(declaring_class, t);
    cur_id = ids->GetElementPtrSize<uintptr_t>(idx, kRuntimePointerSize);
  }
  if (cur_id != 0) {
    return cur_id;
  }
  WriterMutexLock mu(self, *Locks::jni_id_lock_);
  ScopedAssertNoThreadSuspension sants("EncodeJniId critical section.");
  // Check the ids array for a racing id.
  constexpr std::pair<size_t, size_t> counts {
    std::is_same_v<ArtType, ArtField> ? 1 : 0,
    std::is_same_v<ArtType, ArtField> ? 0 : 1,
  };
  StackReflectiveHandleScope<counts.first, counts.second> hs(self);
  t = hs.NewHandle(Canonicalize(t));
  if (!ids.IsNull()) {
    // It's possible we got suspended and structurally redefined during the EnsureIdsArray. We need
    // to get the information again.
    ids = GetIds(declaring_class.Get(), t.Get());
    idx = GetIdIndex(declaring_class.Get(), Canonicalize(t), kRuntimePointerSize);
    CHECK(!ids.IsNull());
    cur_id = ids->GetElementPtrSize<uintptr_t>(idx, kRuntimePointerSize);
    if (cur_id != 0) {
      // We were racing some other thread and lost.
      return cur_id;
    }
  } else {
    // We cannot allocate anything here or don't have an ids array (we might be an obsolete method).
    DCHECK(!CanUseIdArrays(t) || deferred_allocation_refcount_ > 0u)
        << "deferred_allocation_refcount_: " << deferred_allocation_refcount_
        << " t: " << PrettyGeneric(declaring_class, t);
    // Check to see if we raced and lost to another thread.
    bool found = false;
    // simple count-while.
    size_t search_start_index = IdToIndex(GetLinearSearchStartId(t));
    size_t index = 0;
    if constexpr (std::is_same_v<ArtType, ArtField>) {
      index = std::count_if(field_id_map_.cbegin() + search_start_index,
                            field_id_map_.cend(),
                            [&found, &self, t](
                                const std::pair<GcRoot<mirror::Class>, ArtField*>& candidate) {
                              Locks::mutator_lock_->AssertSharedHeld(self);
                              found = found || candidate.second == t.Get();
                              return !found;
                            }) +
             search_start_index;
    } else {
      index = std::count_if(method_id_map_.cbegin() + search_start_index,
                            method_id_map_.cend(),
                            [&found, &self, t](const ArtType* candidate) {
                              Locks::mutator_lock_->AssertSharedHeld(self);
                              found = found || candidate == t.Get();
                              return !found;
                            }) +
             search_start_index;
    }
    if (found) {
      // We were either racing some other thread and lost or this thread was asked to encode the
      // same method multiple times while holding the mutator lock.
      if constexpr (std::is_same_v<ArtType, ArtField>) {
        h_expected_class.Assign(field_id_map_[index].first.Read());
        DCHECK_EQ(field_id_map_[index].second, t.Get())
            << "Expected: "
            << PrettyGeneric(h_expected_class, field_id_map_[index].second)
            << " got " << PrettyGeneric(declaring_class, t)
            << " at index " << index << " (id: " << IndexToId(index) << ").";
      } else {
        DCHECK_EQ(method_id_map_[index], t.Get())
            << "Expected: "
            << PrettyGeneric(Handle<mirror::Class>(), method_id_map_[index])
            << " got " << PrettyGeneric(declaring_class, t)
            << " at index " << index << " (id: " << IndexToId(index) << ").";
      }
      return IndexToId(index);
    }
  }
  cur_id = GetNextId<ArtType>(id_type);
  DCHECK_EQ(cur_id & kFlagMask, 1u);
  size_t cur_index = IdToIndex(cur_id);
  if constexpr (std::is_same_v<ArtType, ArtField>) {
    field_id_map_.reserve(cur_index + 1);
    field_id_map_.resize(std::max(field_id_map_.size(), cur_index + 1),
                         std::make_pair(GcRoot<mirror::Class>(nullptr), nullptr));
    field_id_map_[cur_index] = {GcRoot<mirror::Class>(declaring_class.Get()), t.Get()};
  } else {
    method_id_map_.reserve(cur_index + 1);
    method_id_map_.resize(std::max(method_id_map_.size(), cur_index + 1), nullptr);
    method_id_map_[cur_index] = t.Get();
  }
  if (deferred_allocation_refcount_ > 0) {
    if constexpr (std::is_same_v<ArtType, ArtField>) {
      deferred_field_classes_.reserve(cur_index + 1);
      deferred_field_classes_.resize(std::max(deferred_field_classes_.size(), cur_index + 1));
      deferred_field_classes_[cur_index] = GcRoot<mirror::Class>(declaring_class.Get());
    }
  }
  if (ids.IsNull()) {
    if (kIsDebugBuild && CanUseIdArrays(t)) {
      CHECK_NE(deferred_allocation_refcount_, 0u)
          << "Failed to allocate ids array despite not being forbidden from doing so!";
      Locks::mutator_lock_->AssertExclusiveHeld(self);
    }
  } else {
    ids->SetElementPtrSize(idx, reinterpret_cast<void*>(cur_id), kRuntimePointerSize);
  }
  return cur_id;
}

jfieldID JniIdManager::EncodeFieldId(Handle<mirror::Class> declaring_class, ArtField* field) {
  StackArtFieldHandleScope<1> rhs(Thread::Current());
  return EncodeFieldId(declaring_class, rhs.NewHandle(field));
}

jfieldID JniIdManager::EncodeFieldId(Handle<mirror::Class> declaring_class,
                                     ReflectiveHandle<ArtField> field) {
  auto* res = reinterpret_cast<jfieldID>(EncodeGenericId(declaring_class, field));
  if (kTraceIds && field != nullptr) {
    LOG(INFO) << "Returning " << res << " for field "
              << field->PrettyField(declaring_class.Get());
  }
  return res;
}

jmethodID JniIdManager::EncodeMethodId(ArtMethod* method) {
  StackArtMethodHandleScope<1> rhs(Thread::Current());
  return EncodeMethodId(rhs.NewHandle(method));
}

jmethodID JniIdManager::EncodeMethodId(ReflectiveHandle<ArtMethod> method) {
  if (method == nullptr) {
    return 0u;
  }
  StackHandleScope<1> hs(Thread::Current());
  auto* res = reinterpret_cast<jmethodID>(
      EncodeGenericId(hs.NewHandle(method->GetDeclaringClass()), method));
  if (kTraceIds && method != nullptr) {
    LOG(INFO) << "Returning " << res << " for method " << method->PrettyMethod();
  }
  return res;
}

void JniIdManager::VisitRoots(RootVisitor *visitor) {
  WriterMutexLock mu(Thread::Current(), *Locks::jni_id_lock_);
  for (auto& root : deferred_field_classes_) {
    if (!root.IsNull()) {
      root.VisitRoot(visitor, RootInfo(kRootVMInternal));
    }
  }
  for (auto& pair : field_id_map_) {
    if (!pair.first.IsNull()) {
      pair.first.VisitRoot(visitor, RootInfo(kRootVMInternal));
    }
  }
}

void JniIdManager::Init([[maybe_unused]] Thread* self) {
}

void JniIdManager::VisitReflectiveTargets(ReflectiveValueVisitor* rvv) {
  art::WriterMutexLock mu(Thread::Current(), *Locks::jni_id_lock_);
  for (auto it = field_id_map_.begin(); it != field_id_map_.end(); ++it) {
    ArtField* old_field = it->second;
    uintptr_t id = IndexToId(std::distance(field_id_map_.begin(), it));
    std::optional<RedefinedFieldInfo> field_info =
        rvv->VisitField(old_field,
                        JniIdReflectiveSourceInfo(reinterpret_cast<jfieldID>(id)));
    if (field_info.has_value()) {
      ArtField* new_field = field_info->new_field;
      ObjPtr<mirror::Class> new_class = field_info->new_class;
      it->second = new_field;
      it->first = GcRoot<mirror::Class>(new_class);
      size_t index = IdToIndex(id);
      if (index < deferred_field_classes_.size()) {
        deferred_field_classes_[index] = GcRoot<mirror::Class>(new_class);
      }
      ObjPtr<mirror::Class> old_class = field_info->old_class;
      ObjPtr<mirror::ClassExt> old_ext_data(old_class->GetExtData());
      ObjPtr<mirror::ClassExt> new_ext_data(new_class->GetExtData());
      if (!old_ext_data.IsNull()) {
        // Clear the old field mapping.
        size_t old_off = ArraySlice<ArtField>(old_class->GetFieldsPtr()).OffsetOf(old_field);
        ObjPtr<mirror::PointerArray> array(old_field->IsStatic()
            ? old_ext_data->GetStaticJFieldIDsPointerArray()
            : old_ext_data->GetInstanceJFieldIDsPointerArray());
        if (!array.IsNull()) {
          array->SetElementPtrSize(old_off, 0, kRuntimePointerSize);
        }
      }
      if (!new_ext_data.IsNull()) {
        // Set the new field mapping.
        size_t new_off = ArraySlice<ArtField>(new_class->GetFieldsPtr()).OffsetOf(new_field);
        ObjPtr<mirror::PointerArray> array(new_field->IsStatic()
            ? new_ext_data->GetStaticJFieldIDsPointerArray()
            : new_ext_data->GetInstanceJFieldIDsPointerArray());
        if (!array.IsNull()) {
          array->SetElementPtrSize(new_off, id, kRuntimePointerSize);
        }
      }
    }
  }
  for (auto it = method_id_map_.begin(); it != method_id_map_.end(); ++it) {
    ArtMethod* old_method = *it;
    uintptr_t id = IndexToId(std::distance(method_id_map_.begin(), it));
    ArtMethod* new_method =
        rvv->VisitMethod(old_method, JniIdReflectiveSourceInfo(reinterpret_cast<jmethodID>(id)));
    if (old_method != new_method) {
      *it = new_method;
      ObjPtr<mirror::Class> old_class(old_method->GetDeclaringClass());
      ObjPtr<mirror::Class> new_class(new_method->GetDeclaringClass());
      ObjPtr<mirror::ClassExt> old_ext_data(old_class->GetExtData());
      ObjPtr<mirror::ClassExt> new_ext_data(new_class->GetExtData());
      if (!old_ext_data.IsNull()) {
        // Clear the old method mapping.
        size_t old_off = ArraySlice<ArtMethod>(old_class->GetMethodsPtr()).OffsetOf(old_method);
        ObjPtr<mirror::PointerArray> old_methods(old_ext_data->GetJMethodIDsPointerArray());
        if (!old_methods.IsNull()) {
          old_methods->SetElementPtrSize(old_off, 0, kRuntimePointerSize);
        }
      }
      if (!new_ext_data.IsNull()) {
        // Set the new method mapping.
        size_t new_off = ArraySlice<ArtMethod>(new_class->GetMethodsPtr()).OffsetOf(new_method);
        ObjPtr<mirror::PointerArray> new_methods(new_ext_data->GetJMethodIDsPointerArray());
        if (!new_methods.IsNull()) {
          new_methods->SetElementPtrSize(new_off, id, kRuntimePointerSize);
        }
      }
    }
  }
}

ArtMethod* JniIdManager::DecodeMethodId(jmethodID method) {
  uintptr_t t = reinterpret_cast<uintptr_t>(method);
  if (Runtime::Current()->GetJniIdType() == JniIdType::kIndices && (t & kFlagMask) == 1) {
    ReaderMutexLock mu(Thread::Current(), *Locks::jni_id_lock_);
    size_t index = IdToIndex(t);
    DCHECK_GT(method_id_map_.size(), index);
    return method_id_map_.at(index);
  } else {
    DCHECK_EQ((t % 2), 0u) << "id: " << t;
    return reinterpret_cast<ArtMethod*>(t);
  }
}

std::pair<ObjPtr<mirror::Class>, ArtField*> JniIdManager::DecodeFieldId(jfieldID field) {
  DCHECK_EQ(Runtime::Current()->GetJniIdType(), JniIdType::kIndices);
  uintptr_t t = reinterpret_cast<uintptr_t>(field);
  ReaderMutexLock mu(Thread::Current(), *Locks::jni_id_lock_);
  size_t index = IdToIndex(t);
  DCHECK_GT(field_id_map_.size(), index);
  const auto& pair = field_id_map_.at(index);
  return std::make_pair(pair.first.Read(), pair.second);
}

// This whole defer system is an annoying requirement to allow us to generate IDs during heap-walks
// such as those required for instrumentation tooling.
//
// The defer system works with the normal id-assignment routine to ensure that all the class-ext
// data structures are eventually created and filled in. Basically how it works is the id-assignment
// function will check to see if it has a strong mutator-lock. If it does not then it will try to
// allocate the class-ext data structures normally and fail if it is unable to do so. In the case
// where mutator-lock is being held exclusive no attempt to allocate will be made and the thread
// will CHECK that allocations are being deferred (or that the method is obsolete, in which case
// there is no class-ext to store the method->id map in).
//
// Once the thread is done holding the exclusive mutator-lock it will go back and fill-in the
// class-ext data of all the methods that were added. We do this without the exclusive mutator-lock
// on a copy of the maps before we decrement the deferred refcount. This ensures that any other
// threads running at the same time know they need to perform a linear scan of the id-map. Since we
// don't have the mutator-lock anymore other threads can allocate the class-ext data, meaning our
// copy is fine. The only way additional methods could end up on the id-maps after our copy without
// having class-ext data is if another thread picked up the exclusive mutator-lock and added another
// defer, in which case that thread would fix-up the remaining ids. In this way we maintain eventual
// consistency between the class-ext method/field->id maps and the JniIdManager id->method/field
// maps.
//
// TODO It is possible that another thread to gain the mutator-lock and allocate new ids without
// calling StartDefer. This is basically a race that we should try to catch but doing so is
// rather difficult and since this defer system is only used in very rare circumstances unlikely to
// be worth the trouble.
void JniIdManager::StartDefer() {
  Thread* self = Thread::Current();
  WriterMutexLock mu(self, *Locks::jni_id_lock_);
  if (deferred_allocation_refcount_++ == 0) {
    deferred_allocation_field_id_start_ = next_field_id_;
    deferred_allocation_method_id_start_ = next_method_id_;
  }
}

class JniIdDeferStackReflectiveScope : public BaseReflectiveHandleScope {
 public:
  JniIdDeferStackReflectiveScope() REQUIRES_SHARED(art::Locks::mutator_lock_)
      : BaseReflectiveHandleScope(), methods_(), fields_() {
    PushScope(Thread::Current());
  }

  void Initialize(const std::vector<ArtMethod*>& methods,
                  const std::vector<std::pair<GcRoot<mirror::Class>, ArtField*>>& fields)
      REQUIRES_SHARED(Locks::mutator_lock_) REQUIRES(Roles::uninterruptible_) {
    methods_ = methods;
    fields_.reserve(fields.size());
    for (const auto& pair : fields) {
      fields_.push_back(pair.second);
    }
  }

  ~JniIdDeferStackReflectiveScope() REQUIRES_SHARED(Locks::mutator_lock_) {
    PopScope();
  }

  void VisitTargets(ReflectiveValueVisitor* visitor) override
      REQUIRES_SHARED(Locks::mutator_lock_) {
    for (auto it = methods_.begin(); it != methods_.end(); ++it) {
      if (*it == nullptr) {
        continue;
      }
      *it = visitor->VisitMethod(*it, ReflectiveHandleScopeSourceInfo(this));
    }
    for (auto it = fields_.begin(); it != fields_.end(); ++it) {
      if (*it == nullptr) {
        continue;
      }
      std::optional<RedefinedFieldInfo> new_val =
          visitor->VisitField(*it, ReflectiveHandleScopeSourceInfo(this));
      if (new_val.has_value()) {
        *it = new_val->new_field;
      }
    }
  }

  ArtField** GetFieldPtr(size_t idx) REQUIRES_SHARED(Locks::mutator_lock_) {
    return &fields_[idx];
  }

  ArtMethod** GetMethodPtr(size_t idx) REQUIRES_SHARED(Locks::mutator_lock_) {
    return &methods_[idx];
  }

  size_t NumFields() const {
    return fields_.size();
  }
  size_t NumMethods() const {
    return methods_.size();
  }

 private:
  std::vector<ArtMethod*> methods_;
  std::vector<ArtField*> fields_;
};

void JniIdManager::EndDefer() {
  // Fixup the method->id map.
  Thread* self = Thread::Current();
  auto set_id = [&](auto** t, auto get_declaring_class, uintptr_t id)
      REQUIRES_SHARED(Locks::mutator_lock_) {
    if (t == nullptr) {
      return;
    }
    ObjPtr<mirror::Class> klass = get_declaring_class(*t);
    bool alloc_failure = EnsureIdsArray(self, klass, *t);
    size_t idx = GetIdIndex(klass, (*t), kRuntimePointerSize);
    ObjPtr<mirror::PointerArray> ids = GetIds(klass, (*t));
    CHECK(!alloc_failure) << "Could not allocate jni ids array!";
    if (ids.IsNull()) {
      return;
    }
    if (kIsDebugBuild) {
      uintptr_t old_id = ids->GetElementPtrSize<uintptr_t, kRuntimePointerSize>(idx);
      if (old_id != 0) {
        DCHECK_EQ(old_id, id);
      }
    }
    ids->SetElementPtrSize(idx, reinterpret_cast<void*>(id), kRuntimePointerSize);
  };
  // To ensure eventual consistency this depends on the fact that the method_id_map_ and
  // field_id_map_ are the ultimate source of truth and no id is ever reused to be valid. It also
  // relies on all threads always getting calling StartDefer if they are going to be allocating jni
  // ids while suspended. If a thread tries to do so while it doesn't have a scope we could miss
  // ids.
  // TODO We should use roles or something to verify that this requirement is not broken.
  //
  // If another thread comes along and adds more methods to the list after
  // copying either (1) the id-maps are already present for the method and everything is fine, (2)
  // the thread is not suspended and so can create the ext-data and id lists or, (3) the thread also
  // suspended everything and incremented the deferred_allocation_refcount_ so it will fix up new
  // ids when it finishes.
  Locks::mutator_lock_->AssertNotExclusiveHeld(self);
  Locks::mutator_lock_->AssertSharedHeld(self);
  JniIdDeferStackReflectiveScope jidsrs;
  uintptr_t method_start_id;
  uintptr_t field_start_id;
  VariableSizedHandleScope class_hs(self);
  std::vector<Handle<mirror::Class>> local_field_classes;
  {
    ReaderMutexLock mu(self, *Locks::jni_id_lock_);
    ScopedAssertNoThreadSuspension sants(__FUNCTION__);
    jidsrs.Initialize(method_id_map_, field_id_map_);
    method_start_id = deferred_allocation_method_id_start_;
    field_start_id = deferred_allocation_field_id_start_;

    size_t field_start_idx = IdToIndex(field_start_id);
    for (size_t index = field_start_idx; index < jidsrs.NumFields(); ++index) {
      DCHECK_LT(index, deferred_field_classes_.size());
      local_field_classes.push_back(class_hs.NewHandle(deferred_field_classes_[index].Read()));
    }
  }

  for (size_t index = kIsDebugBuild ? 0 : IdToIndex(method_start_id); index < jidsrs.NumMethods();
       ++index) {
    set_id(jidsrs.GetMethodPtr(index),
           [](ArtMethod* method) REQUIRES_SHARED(Locks::mutator_lock_) {
             return method->GetDeclaringClass();
           },
           IndexToId(index));
  }
  size_t field_start_idx = IdToIndex(field_start_id);
  for (size_t index = field_start_idx; index < jidsrs.NumFields(); ++index) {
    Handle<mirror::Class> declaring_class = local_field_classes[index - field_start_idx];
    set_id(jidsrs.GetFieldPtr(index),
           [declaring_class](ArtField* field ATTRIBUTE_UNUSED)
               REQUIRES_SHARED(Locks::mutator_lock_) {
             return declaring_class.Get();
           },
           IndexToId(index));
  }
  WriterMutexLock mu(self, *Locks::jni_id_lock_);
  DCHECK_GE(deferred_allocation_refcount_, 1u);
  if (--deferred_allocation_refcount_ == 0) {
    deferred_allocation_field_id_start_ = 0;
    deferred_allocation_method_id_start_ = 0;
    deferred_field_classes_.clear();
  }
}

ScopedEnableSuspendAllJniIdQueries::ScopedEnableSuspendAllJniIdQueries()
    : manager_(Runtime::Current()->GetJniIdManager()) {
  manager_->StartDefer();
}

ScopedEnableSuspendAllJniIdQueries::~ScopedEnableSuspendAllJniIdQueries() {
  manager_->EndDefer();
}

};  // namespace jni
};  // namespace art
