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

#include <cstdint>
#include <ctime>
#include <string.h>
#include <utility>
#include <vector>

#include "object.h"

#include "array-inl.h"
#include "art_field-inl.h"
#include "art_field.h"
#include "base/bit_utils.h"
#include "base/offsets.h"
#include "class-inl.h"
#include "class.h"
#include "class_linker-inl.h"
#include "com_android_art_flags.h"
#include "dex/descriptors_names.h"
#include "dex/dex_file-inl.h"
#include "gc/accounting/card_table-inl.h"
#include "gc/heap-inl.h"
#include "gc/verify_object.h"
#include "handle_scope-inl.h"
#include "iftable-inl.h"
#include "mirror/class_flags.h"
#include "mirror/object_reference.h"
#include "monitor.h"
#include "object-inl.h"
#include "object-refvisitor-inl.h"
#include "object_array-inl.h"
#include "read_barrier_option.h"
#include "runtime.h"
#include "runtime_globals.h"
#include "thread.h"
#include "throwable.h"
#include "well_known_classes.h"

namespace art HIDDEN {
namespace mirror {

Atomic<uint32_t> Object::hash_code_seed(987654321U + std::time(nullptr));

class CopyReferenceFieldsWithReadBarrierVisitor {
 public:
  explicit CopyReferenceFieldsWithReadBarrierVisitor(ObjPtr<Object> dest_obj)
      : dest_obj_(dest_obj) {}

  void operator()(ObjPtr<Object> obj, MemberOffset offset, bool /* is_static */) const
      ALWAYS_INLINE REQUIRES_SHARED(Locks::mutator_lock_) {
    // GetFieldObject() contains a RB.
    ObjPtr<Object> ref = obj->GetFieldObject<Object>(offset);
    // No WB here as a large object space does not have a card table
    // coverage. Instead, cards will be marked separately.
    dest_obj_->SetFieldObjectWithoutWriteBarrier<false, false>(offset, ref);
  }

  void operator()(ObjPtr<mirror::Class> klass, ObjPtr<mirror::Reference> ref) const
      ALWAYS_INLINE REQUIRES_SHARED(Locks::mutator_lock_) {
    // Copy java.lang.ref.Reference.referent which isn't visited in
    // Object::VisitReferences().
    DCHECK(klass->IsTypeOfReferenceClass());
    this->operator()(ref, mirror::Reference::ReferentOffset(), false);
  }

  // Unused since we don't copy class native roots.
  void VisitRootIfNonNull(
      [[maybe_unused]] mirror::CompressedReference<mirror::Object>* root) const {}
  void VisitRoot([[maybe_unused]] mirror::CompressedReference<mirror::Object>* root) const {}

 private:
  const ObjPtr<Object> dest_obj_;
};

void Object::CopyRawObjectData(uint8_t* dst_bytes,
                               ObjPtr<mirror::Object> src,
                               size_t num_bytes) {
  // Copy instance data.  Don't assume memcpy copies by words (b/32012820).
  const size_t offset = sizeof(Object);
  uint8_t* src_bytes = reinterpret_cast<uint8_t*>(src.Ptr()) + offset;
  dst_bytes += offset;
  DCHECK_ALIGNED(src_bytes, sizeof(uintptr_t));
  DCHECK_ALIGNED(dst_bytes, sizeof(uintptr_t));
  // Use word sized copies to begin.
  while (num_bytes >= sizeof(uintptr_t)) {
    reinterpret_cast<Atomic<uintptr_t>*>(dst_bytes)->store(
        reinterpret_cast<Atomic<uintptr_t>*>(src_bytes)->load(std::memory_order_relaxed),
        std::memory_order_relaxed);
    src_bytes += sizeof(uintptr_t);
    dst_bytes += sizeof(uintptr_t);
    num_bytes -= sizeof(uintptr_t);
  }
  // Copy possible 32 bit word.
  if (sizeof(uintptr_t) != sizeof(uint32_t) && num_bytes >= sizeof(uint32_t)) {
    reinterpret_cast<Atomic<uint32_t>*>(dst_bytes)->store(
        reinterpret_cast<Atomic<uint32_t>*>(src_bytes)->load(std::memory_order_relaxed),
        std::memory_order_relaxed);
    src_bytes += sizeof(uint32_t);
    dst_bytes += sizeof(uint32_t);
    num_bytes -= sizeof(uint32_t);
  }
  // Copy remaining bytes, avoid going past the end of num_bytes since there may be a redzone
  // there.
  while (num_bytes > 0) {
    reinterpret_cast<Atomic<uint8_t>*>(dst_bytes)->store(
        reinterpret_cast<Atomic<uint8_t>*>(src_bytes)->load(std::memory_order_relaxed),
        std::memory_order_relaxed);
    src_bytes += sizeof(uint8_t);
    dst_bytes += sizeof(uint8_t);
    num_bytes -= sizeof(uint8_t);
  }
}

ObjPtr<Object> Object::CopyObject(ObjPtr<mirror::Object> dest,
                                  ObjPtr<mirror::Object> src,
                                  size_t num_bytes) {
  // Copy everything but the header.
  CopyRawObjectData(reinterpret_cast<uint8_t*>(dest.Ptr()), src, num_bytes - sizeof(Object));

  if (gUseReadBarrier) {
    // We need a RB here. After copying the whole object above, copy references fields one by one
    // again with a RB to make sure there are no from space refs. TODO: Optimize this later?
    CopyReferenceFieldsWithReadBarrierVisitor visitor(dest);
    src->VisitReferences(visitor, visitor);
  }
  // Perform write barriers on copied object references.
  ObjPtr<Class> c = src->GetClass();
  if (c->IsArrayClass()) {
    if (!c->GetComponentType()->IsPrimitive()) {
      ObjPtr<ObjectArray<Object>> array = dest->AsObjectArray<Object>();
      WriteBarrier::ForArrayWrite(dest, 0, array->GetLength());
    }
  } else {
    WriteBarrier::ForEveryFieldWrite(dest);
  }
  return dest;
}

// An allocation pre-fence visitor that copies the object.
class CopyObjectVisitor {
 public:
  CopyObjectVisitor(Handle<Object>* orig, size_t num_bytes)
      : orig_(orig), num_bytes_(num_bytes) {}

  void operator()(ObjPtr<Object> obj, [[maybe_unused]] size_t usable_size) const
      REQUIRES_SHARED(Locks::mutator_lock_) {
    Object::CopyObject(obj, orig_->Get(), num_bytes_);
  }

 private:
  Handle<Object>* const orig_;
  const size_t num_bytes_;
  DISALLOW_COPY_AND_ASSIGN(CopyObjectVisitor);
};

ObjPtr<Object> Object::Clone(Handle<Object> h_this, Thread* self) {
  CHECK(!h_this->IsClass()) << "Can't clone classes.";
  // Object::SizeOf gets the right size even if we're an array. Using c->AllocObject() here would
  // be wrong.
  gc::Heap* heap = Runtime::Current()->GetHeap();
  size_t num_bytes = h_this->SizeOf();
  CopyObjectVisitor visitor(&h_this, num_bytes);
  // Unclear whether this should ever allocate a nonmovable object. This is conservative.
  ObjPtr<Object> copy =
      heap->IsNonMovable(h_this.Get())
          ? heap->AllocNonMovableObject(self, h_this->GetClass(), num_bytes, visitor)
          : heap->AllocObject(self, h_this->GetClass(), num_bytes, visitor);
  if (h_this->GetClass()->IsFinalizable()) {
    heap->AddFinalizerReference(self, &copy);
  }
  return copy;
}

uint32_t Object::GenerateIdentityHashCode() {
  uint32_t expected_value, new_value;
  do {
    expected_value = hash_code_seed.load(std::memory_order_relaxed);
    new_value = expected_value * 1103515245 + 12345;
  } while (!hash_code_seed.CompareAndSetWeakRelaxed(expected_value, new_value) ||
      (expected_value & LockWord::kHashMask) == 0);
  return expected_value & LockWord::kHashMask;
}

void Object::SetHashCodeSeed(uint32_t new_seed) {
  hash_code_seed.store(new_seed, std::memory_order_relaxed);
}

bool Object::CompareStatewise(ObjPtr<mirror::Object> that, ObjPtr<mirror::Object> other)
    REQUIRES_SHARED(Locks::mutator_lock_) {
  DCHECK(that != nullptr);
  DCHECK(other != nullptr);
  DCHECK_EQ(that->GetClass(), other->GetClass()) << "Tried to compare "
                                                 << that->GetClass()->PrettyClass()
                                                 << " and "
                                                 << other->GetClass()->PrettyClass();
  DCHECK(that->IsValueObject()) << that->GetClass()->PrettyClass();

  ScopedAssertNoThreadSuspension sants(__FUNCTION__);

  // Access flags and object size can be read w/o barrier.
  Class* klazz = that->GetClass<kDefaultVerifyFlags, kWithoutReadBarrier>();
  bool object_has_no_references = (klazz->GetClassFlags() & kClassFlagNoReferenceFields) != 0;

  constexpr uint32_t start = mirror::Object::InstanceSize();
  uint32_t end = RoundUp(klazz->GetObjectSize(), kObjectAlignment);

  if (object_has_no_references) {
    uint8_t* lhs = reinterpret_cast<uint8_t*>(that.Ptr()) + start;
    uint8_t* rhs = reinterpret_cast<uint8_t*>(other.Ptr()) + start;

    return memcmp(lhs, rhs, end - start) == 0;
  }

  uint32_t refs_offset = klazz->GetReferenceInstanceOffsets();
  if ((refs_offset & Class::kVisitReferencesSlowpathMask) == 0) {
    // `kVisitReferencesSlowpathMask` check above being true means that
    //   1) Instances of `klazz` have reference fields, and
    //   2) There are at most 31 of such fields.
    // Slow path (when `klazz` has more than 31 reference fields) is not special-cased and is
    // handled in the field-by-field comparison below: the nature of such value classes is not yet
    // known.
    DCHECK_NE(refs_offset, 0u);
    DCHECK_EQ(sizeof(uint32_t), sizeof(HeapReference<mirror::Object>));
    bool diff_is_in_a_value_class_field = false;
    for (uint32_t offset = start; offset < end; offset += sizeof(uint32_t)) {
      uint32_t lhs = that->GetField32(MemberOffset(offset));
      uint32_t rhs = other->GetField32(MemberOffset(offset));

      if (lhs != rhs) {
        uint32_t index = (offset - start) / sizeof(uint32_t);
        DCHECK_LT(index, 31u);
        // Difference is in a reference field.
        if ((refs_offset & (1 << index)) != 0) {
          // All instance fields in value classes are implicitly final, hence are not volatile.
          mirror::Object* lhs_ref = that->GetFieldObject<mirror::Object>(MemberOffset(offset));
          mirror::Object* rhs_ref = other->GetFieldObject<mirror::Object>(MemberOffset(offset));

          // This can be false only in the case of read barriers.
          if (lhs_ref != rhs_ref) {
            if (lhs_ref == nullptr || rhs_ref == nullptr) {
              return false;
            }
            if (lhs_ref->IsValueObject() && rhs_ref->IsValueObject()) {
              // If both `lhs_ref` and `rhs_ref` are value classes they need to be compared
              // field-by-field - bailout.
              diff_is_in_a_value_class_field = true;
              break;
            } else {
              // 1) One reference is value class instance and another is not: they can't be
              // equal.
              // 2) Both are identity classes: `lhs_ref != rhs_ref` means that they are
              // different objects.
              return false;
            }
          }
        } else {
          return false;
        }
      }
    }
    if (!diff_is_in_a_value_class_field) {
      return true;
    }
  }

  std::vector<std::pair<ObjPtr<mirror::Object>, ObjPtr<mirror::Object>>> worklog;
  worklog.emplace_back(that, other);

  while (!worklog.empty()) {
    auto [lhs, rhs] = worklog.back();
    worklog.pop_back();
    Class* clazz = lhs->GetClass();
    DCHECK_EQ(clazz, rhs->GetClass()) << "Tried to compare "
                                      << clazz->PrettyClass()
                                      << " and "
                                      << rhs->GetClass()->PrettyClass();
    DCHECK(clazz->IsValueClass()) << clazz->PrettyClass();

    // Super class being null means that `clazz` is `java.lang.Object`.
    for (; clazz->GetSuperClass() != nullptr; clazz = clazz->GetSuperClass().Ptr()) {
      for (ArtField& f : clazz->GetFields()) {
        if (f.IsStatic() || !f.IsValid()) {
          continue;
        }
        DCHECK(f.IsFinal()) << f.PrettyField(clazz);
        switch (f.GetTypeAsPrimitiveType(clazz)) {
          case Primitive::kPrimNot: {
            ObjPtr<mirror::Object> lhs_ref_field = f.GetObject(clazz, lhs);
            ObjPtr<mirror::Object> rhs_ref_field = f.GetObject(clazz, rhs);
            if (lhs_ref_field == rhs_ref_field) {
              break;
            }
            if (lhs_ref_field == nullptr || rhs_ref_field == nullptr) {
              return false;
            }
            if (lhs_ref_field
                    ->GetClass<kDefaultVerifyFlags, kWithoutReadBarrier>()
                    ->IsValueClass() &&
                lhs_ref_field->GetClass() == rhs_ref_field->GetClass()) {
              worklog.emplace_back(lhs_ref_field, rhs_ref_field);
            } else {
              return false;
            }
            break;
          }
          case Primitive::kPrimByte:
            if (f.GetByte(clazz, lhs) != f.GetByte(clazz, rhs)) {
              return false;
            }
            break;
          case Primitive::kPrimBoolean:
            if (f.GetBoolean(clazz, lhs) != f.GetBoolean(clazz, rhs)) {
              return false;
            }
            break;
          case Primitive::kPrimChar:
            if (f.GetChar(clazz, lhs) != f.GetChar(clazz, rhs)) {
              return false;
            }
            break;
          case Primitive::kPrimShort:
            if (f.GetShort(clazz, lhs) != f.GetShort(clazz, rhs)) {
              return false;
            }
            break;
          case Primitive::kPrimInt:
          case Primitive::kPrimFloat:
            if (f.Get32(clazz, lhs) != f.Get32(clazz, rhs)) {
              return false;
            }
            break;
          case Primitive::kPrimLong:
          case Primitive::kPrimDouble:
            if (f.Get64(clazz, lhs) != f.Get64(clazz, rhs)) {
              return false;
            }
            break;
          case Primitive::kPrimVoid:
            UNREACHABLE();
        }
      }
    }
  }
  return true;
}

namespace {

int32_t IdentityHashCodeValueClass(Handle<Object> obj) REQUIRES_SHARED(Locks::mutator_lock_) {
  DCHECK(com::android::art::flags::value_classes());
  DCHECK(obj != nullptr);
  DCHECK(obj->IsValueObject());

  LockWord lw = obj->GetLockWord(false);
  if (lw.GetState() == LockWord::kHashCode) {
    return lw.GetHashCode();
  } else {
    DCHECK_EQ(lw.GetState(), LockWord::kUnlocked);
  }

  StackHandleScope<1> hs(Thread::Current());

  int32_t hash = 0;
  Handle<Class> klazz = hs.NewHandle(obj->GetClass());

  constexpr uint32_t start = kObjectHeaderSize;
  uint32_t end = RoundUp(klazz->GetObjectSize(), kObjectAlignment);

  // Non-flattened value objects have headers and identity hash code can be stored there like
  // it's done for regular (identity) objects so it's calculated only once.
  // Unlike `==` implementation, here calls are done recursively - that make updating header
  // simpler (otherwise items in worklog need to be stored in such a way that we detect once all
  // children objects were visited).

  // To make hashes of classes with identical layout different.
  hash += klazz->IdentityHashCode();

  // Value classes identity hash code is currently calculated in the following way:
  //   * Classes w/o references: hash code is the sum of its 32-bit chunks.
  //   * Classes w/ references: sum of identity hash codes of stored references and
  //     the rest non-reference 32-bit chunks.

  // Class has no references.
  if ((klazz->GetClassFlags() & kClassFlagNoReferenceFields) != 0) {
    for (uint32_t offset = start; offset < end; offset += sizeof(uint32_t)) {
      hash += obj->GetField32(MemberOffset(offset));
    }
  } else {
    auto segment_hash_code =
        [obj, &hash](uint32_t start_offset, uint32_t end_offset, uint32_t ref_offsets)
            REQUIRES_SHARED(Locks::mutator_lock_) {
      DCHECK_EQ(sizeof(uint32_t), sizeof(HeapReference<Object>));
      DCHECK_EQ(start_offset % kObjectAlignment, 0u);
      DCHECK_EQ(end_offset % kObjectAlignment, 0u);
      while (ref_offsets != 0) {
        DCHECK_LT(start_offset, end_offset);
        if ((ref_offsets & 1) != 0) {
          mirror::Object* ref_field =
              obj->GetFieldObject<mirror::Object>(MemberOffset(start_offset));
          if (ref_field != nullptr) {
            hash += ref_field->IdentityHashCode();
          }
        } else {
          hash += obj->GetField32(MemberOffset(start_offset));
        }
        ref_offsets >>= 1;
        start_offset += sizeof(HeapReference<Object>);
      }
      while (start_offset < end_offset) {
        hash += obj->GetField32(MemberOffset(start_offset));
        start_offset += sizeof(uint32_t);
      }
    };
    uint32_t ref_offsets = klazz->GetReferenceInstanceOffsets();
    DCHECK_NE(ref_offsets, 0u) << klazz->PrettyDescriptor();
    if ((ref_offsets & Class::kVisitReferencesSlowpathMask) == 0) {
      segment_hash_code(kObjectHeaderSize, end, ref_offsets);
    } else {
      uint32_t bitmap_num_words = ref_offsets & ~Class::kVisitReferencesSlowpathMask;
      uint32_t class_size = klazz->GetClassSize();
      for (size_t i = 0; i < bitmap_num_words; ++i) {
        uint32_t* overflow_bitmap = reinterpret_cast<uint32_t*>(
            reinterpret_cast<uint8_t*>(klazz.Get()) +
            (class_size - bitmap_num_words * sizeof(uint32_t)));
        segment_hash_code(kObjectHeaderSize + i * sizeof(HeapReference<Object>) * 32,
                          std::min(end,
                                   dchecked_integral_cast<uint32_t>(
                                       kObjectHeaderSize +
                                           (i + 1) * sizeof(HeapReference<Object>) * 32u)),
                          overflow_bitmap[i]);
      }
      uint32_t bitmap_coverage_end = kObjectHeaderSize +
                                     bitmap_num_words * sizeof(HeapReference<Object>) * 32;
      if (end > bitmap_coverage_end) {
        segment_hash_code(bitmap_coverage_end, end, /*ref_offsets=*/ 0u);
      }
    }
  }

  // Current implementation is just a sum of 32-bit chunk and if a class holds one single int then
  // identity hash codes of instances holding subsequent ints differentiating in high bits only
  // have the same lower `LockWord::kHashSize` bits. Hence higher bits of hash should be utilized
  // too.
  return (hash & LockWord::kHashMask) ^ (static_cast<uint32_t>(hash) >> LockWord::kHashSize);
}

}  // namespace

template <bool kAllowInflation>
int32_t Object::IdentityHashCodeHelper() {
  ObjPtr<Object> current_this = this;  // The this pointer may get invalidated by thread suspension.
  if (kIsDebugBuild && com::android::art::flags::value_classes()) {
    Class* klazz = current_this->GetClass<kDefaultVerifyFlags, kWithoutReadBarrier>();
    if (klazz->IsValueClass()) {
      LockWord::LockState lock_state = current_this->GetLockWord(false).GetState();
      CHECK(lock_state == LockWord::kUnlocked || lock_state == LockWord::kHashCode)
          << "Unexpected LockWord state (" << lock_state << ") in " << klazz->PrettyDescriptor();
    }
  }

  while (true) {
    LockWord lw = current_this->GetLockWord(false);
    switch (lw.GetState()) {
      case LockWord::kUnlocked: {
        // Try to compare and swap in a new hash, if we succeed we will return the hash on the next
        // loop iteration.
        int32_t hash;
        if (com::android::art::flags::value_classes() && current_this->IsValueObject()) {
          StackHandleScope<1> hs(Thread::Current());
          Handle<Object> h_this = hs.NewHandle(current_this);
          hash = IdentityHashCodeValueClass(h_this);
          current_this = h_this.Get();
        } else {
          hash = GenerateIdentityHashCode();
        }
        LockWord hash_word = LockWord::FromHashCode(hash, lw.GCState());
        DCHECK_EQ(hash_word.GetState(), LockWord::kHashCode);
        // Use a strong CAS to prevent spurious failures since these can make the boot image
        // non-deterministic.
        if (current_this->CasLockWord(lw, hash_word, CASMode::kStrong, std::memory_order_relaxed)) {
          return hash_word.GetHashCode();
        }
        break;
      }
      case LockWord::kThinLocked: {
        if (!kAllowInflation) {
          return 0;
        }
        // Inflate the thin lock to a monitor and stick the hash code inside of the monitor. May
        // fail spuriously.
        Thread* self = Thread::Current();
        StackHandleScope<1> hs(self);
        Handle<mirror::Object> h_this(hs.NewHandle(current_this));
        Monitor::InflateThinLocked(self, h_this, lw, GenerateIdentityHashCode());
        // A GC may have occurred when we switched to kBlocked.
        current_this = h_this.Get();
        break;
      }
      case LockWord::kFatLocked: {
        // Already inflated, return the hash stored in the monitor.
        Monitor* monitor = lw.FatLockMonitor();
        DCHECK(monitor != nullptr);
        return monitor->GetHashCode();
      }
      case LockWord::kHashCode: {
        return lw.GetHashCode();
      }
      default: {
        LOG(FATAL) << "Invalid state during hashcode " << lw.GetState();
        UNREACHABLE();
      }
    }
  }
}

int32_t Object::IdentityHashCode() { return IdentityHashCodeHelper</* kAllowInflation= */ true>(); }

int32_t Object::IdentityHashCodeNoInflation() {
  return IdentityHashCodeHelper</* kAllowInflation= */ false>();
}

void Object::CheckFieldAssignmentImpl(MemberOffset field_offset, ObjPtr<Object> new_value) {
  ObjPtr<Class> c = GetClass();
  Runtime* runtime = Runtime::Current();
  if (runtime->GetClassLinker() == nullptr || !runtime->IsStarted() ||
      !runtime->GetHeap()->IsObjectValidationEnabled() || !c->IsResolved()) {
    return;
  }
  for (ObjPtr<Class> cur = c; cur != nullptr; cur = cur->GetSuperClass()) {
    for (ArtField& field : cur->GetFields()) {
      if (!field.IsStatic() && field.GetOffset().Int32Value() == field_offset.Int32Value()) {
        CHECK_NE(field.GetTypeAsPrimitiveType(cur), Primitive::kPrimNot);
        // TODO: resolve the field type for moving GC.
        ObjPtr<mirror::Class> field_type =
            kMovingCollector ? field.LookupResolvedType(cur) : field.ResolveType(cur);
        if (field_type != nullptr) {
          CHECK(field_type->IsAssignableFrom(new_value->GetClass()));
        }
        return;
      }
    }
  }
  if (c->IsArrayClass()) {
    // Bounds and assign-ability done in the array setter.
    return;
  }
  if (IsClass()) {
    ObjPtr<Class> declaring_class = AsClass();
    for (ArtField& field : declaring_class->GetFields()) {
      if (field.IsStatic() && field.GetOffset().Int32Value() == field_offset.Int32Value()) {
        CHECK_NE(field.GetTypeAsPrimitiveType(declaring_class), Primitive::kPrimNot);
        // TODO: resolve the field type for moving GC.
        ObjPtr<mirror::Class> field_type = kMovingCollector
                                               ? field.LookupResolvedType(declaring_class)
                                               : field.ResolveType(declaring_class);
        if (field_type != nullptr) {
          CHECK(field_type->IsAssignableFrom(new_value->GetClass()));
        }
        return;
      }
    }
  }
  LOG(FATAL) << "Failed to find field for assignment to " << reinterpret_cast<void*>(this)
             << " of type " << c->PrettyDescriptor() << " at offset " << field_offset;
  UNREACHABLE();
}

std::pair<ObjPtr<Class>, ArtField*> Object::FindFieldByOffset(MemberOffset offset) {
  return IsClass() ? ArtField::FindStaticFieldWithOffset(AsClass(), offset.Uint32Value())
      : ArtField::FindInstanceFieldWithOffset(GetClass(), offset.Uint32Value());
}

std::string Object::PrettyTypeOf(ObjPtr<mirror::Object> obj) {
  return (obj == nullptr) ? "null" : obj->PrettyTypeOf();
}

std::string Object::PrettyTypeOf() {
  // From-space version is the same as the to-space version since the dex file never changes.
  // Avoiding the read barrier here is important to prevent recursive AssertToSpaceInvariant
  // issues.
  ObjPtr<mirror::Class> klass = GetClass<kDefaultVerifyFlags, kWithoutReadBarrier>();
  if (klass == nullptr) {
    return "(raw)";
  }
  std::string temp;
  std::string result(PrettyDescriptor(klass->GetDescriptor(&temp)));
  if (klass->IsClassClass()) {
    result += "<" + PrettyDescriptor(AsClass()->GetDescriptor(&temp)) + ">";
  }
  return result;
}

}  // namespace mirror
}  // namespace art
