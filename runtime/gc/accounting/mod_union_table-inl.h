/*
 * Copyright (C) 2012 The Android Open Source Project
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

#ifndef ART_RUNTIME_GC_ACCOUNTING_MOD_UNION_TABLE_INL_H_
#define ART_RUNTIME_GC_ACCOUNTING_MOD_UNION_TABLE_INL_H_

#include "gc/heap.h"
#include "gc/space/space.h"
#include "mod_union_table.h"

namespace art HIDDEN {
namespace gc {
namespace accounting {

// A mod-union table to record image references to the alloc spaces.
class ModUnionTableToAllocspace : public ModUnionTableReferenceCache {
 public:
  explicit ModUnionTableToAllocspace(const std::string& name,
                                     Heap* heap,
                                     space::ContinuousSpace* space)
      : ModUnionTableReferenceCache(name, heap, space) {}

  bool ShouldAddReference(const mirror::Object* ref) const override ALWAYS_INLINE
      REQUIRES_SHARED(Locks::mutator_lock_) {
    return !space_->Contains(ref) && heap_->ObjectIsInAllocSpace(ref);
  }
};

}  // namespace accounting
}  // namespace gc
}  // namespace art

#endif  // ART_RUNTIME_GC_ACCOUNTING_MOD_UNION_TABLE_INL_H_
