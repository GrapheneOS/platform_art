/*
 * Copyright (C) 2015 The Android Open Source Project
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

#include "field-inl.h"

#include "class-inl.h"
#include "dex_cache-inl.h"
#include "object-inl.h"
#include "object_array-inl.h"
#include "write_barrier.h"

namespace art HIDDEN {
namespace mirror {

void Field::VisitTarget(ReflectiveValueVisitor* v) {
  HeapReflectiveSourceInfo hrsi(kSourceJavaLangReflectField, this);
  ArtField* orig = GetArtField();
  std::optional<RedefinedFieldInfo> field_info = v->VisitField(orig, hrsi);
  if (field_info.has_value()) {
    SetOffset<false>(field_info->new_field->GetOffset().Int32Value());
    SetDeclaringClass<false>(field_info->new_class);
    SetArtFieldIndex<false>(GetDeclaringClass()->GetFieldIndex(field_info->new_field));
    WriteBarrier::ForEveryFieldWrite(this);
  }
  DCHECK_EQ(field_info.has_value() ? field_info->new_field : orig, GetArtField());
}

ArtField* Field::GetArtField() {
  ObjPtr<mirror::Class> declaring_class = GetDeclaringClass();
  return declaring_class->GetField(GetArtFieldIndex());
}

ObjPtr<mirror::Field> Field::CreateFromArtField(Thread* self,
                                                Handle<mirror::Class> declaring_class,
                                                ArtField* field,
                                                bool force_resolve) {
  StackHandleScope<2> hs(self);
  // Try to resolve type before allocating since this is a thread suspension point.
  Handle<mirror::Class> type = hs.NewHandle(field->ResolveType(declaring_class.Get()));

  if (type == nullptr) {
    DCHECK(self->IsExceptionPending());
    if (force_resolve) {
      return nullptr;
    } else {
      // Can't resolve, clear the exception if it isn't OOME and continue with a null type.
      mirror::Throwable* exception = self->GetException();
      if (exception->GetClass()->DescriptorEquals("Ljava/lang/OutOfMemoryError;")) {
        return nullptr;
      }
      self->ClearException();
    }
  }
  auto ret = hs.NewHandle(ObjPtr<Field>::DownCast(GetClassRoot<Field>()->AllocObject(self)));
  if (UNLIKELY(ret == nullptr)) {
    self->AssertPendingOOMException();
    return nullptr;
  }
  // We're initializing a newly allocated object, so we do not need to record that under
  // a transaction. If the transaction is aborted, the whole object shall be unreachable.
  ret->SetType</*kTransactionActive=*/ false, /*kCheckTransaction=*/ false>(type.Get());
  ret->SetDeclaringClass</*kTransactionActive=*/ false, /*kCheckTransaction=*/ false>(
      declaring_class.Get());
  ret->SetAccessFlags</*kTransactionActive=*/ false, /*kCheckTransaction=*/ false>(
      field->GetAccessFlags());
  ret->SetArtFieldIndex</*kTransactionActive=*/ false, /*kCheckTransaction=*/ false>(
      declaring_class->GetFieldIndex(field));
  ret->SetOffset</*kTransactionActive=*/ false, /*kCheckTransaction=*/ false>(
      field->GetOffset().Int32Value());
  return ret.Get();
}

}  // namespace mirror
}  // namespace art
