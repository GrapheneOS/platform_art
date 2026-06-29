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

#include "base/macros.h"
#include "callee_save_frame.h"
#include "mirror/class-inl.h"
#include "mirror/object.h"
#include "obj_ptr.h"
#include "thread.h"

namespace art HIDDEN {

extern "C" int artCompareValueObjects(mirror::Object* lhs,
                                      mirror::Object* rhs,
                                      Thread* self)
    REQUIRES_SHARED(Locks::mutator_lock_) {
  ScopedQuickEntrypointChecks sqec(self);
  DCHECK(lhs != nullptr);
  DCHECK(rhs != nullptr);
  DCHECK(lhs->GetClass()->IsValueClass()) << lhs->GetClass()
                                          << " is not a value class";
  DCHECK(rhs->GetClass()->IsValueClass()) << rhs->GetClass()
                                          << " is not a value class";
  return art::mirror::Object::CompareStatewise(lhs, rhs) ? 1 : 0;
}

}  // namespace art
