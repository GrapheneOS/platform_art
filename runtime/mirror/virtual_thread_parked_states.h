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

#ifndef ART_RUNTIME_MIRROR_VIRTUAL_THREAD_PARKED_STATES_H_
#define ART_RUNTIME_MIRROR_VIRTUAL_THREAD_PARKED_STATES_H_

#include "base/macros.h"
#include "mirror/object_array.h"
#include "obj_ptr.h"
#include "object.h"
#include "virtual_thread_frame.h"

namespace art HIDDEN {

struct VirtualThreadParkedStatesOffsets;

namespace mirror {

// C++ mirror of dalvik.system.VirtualThreadParkedStates
class MANAGED VirtualThreadParkedStates final : public Object {
 public:
  MIRROR_CLASS("Ldalvik/system/VirtualThreadParkedStates;");

  static ObjPtr<VirtualThreadParkedStates> Alloc(Thread* self)
      REQUIRES_SHARED(Locks::mutator_lock_);

  ObjPtr<ObjectArray<VirtualThreadFrame>> GetFrames() REQUIRES_SHARED(Locks::mutator_lock_);
  template <bool kTransactionActive = false>
  void SetFrames(ObjPtr<ObjectArray<VirtualThreadFrame>> frames)
      REQUIRES_SHARED(Locks::mutator_lock_);

 private:
  HeapReference<ObjectArray<VirtualThreadFrame>> frames_;

  static constexpr MemberOffset FramesOffset() {
    return MemberOffset(OFFSETOF_MEMBER(VirtualThreadParkedStates, frames_));
  }

  friend struct art::VirtualThreadParkedStatesOffsets;  // For VisitReferences
  DISALLOW_IMPLICIT_CONSTRUCTORS(VirtualThreadParkedStates);
};

}  // namespace mirror
}  // namespace art

#endif  // ART_RUNTIME_MIRROR_VIRTUAL_THREAD_PARKED_STATES_H_
