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

#ifndef ART_RUNTIME_MIRROR_VIRTUAL_THREAD_PARKED_STATES_INL_H_
#define ART_RUNTIME_MIRROR_VIRTUAL_THREAD_PARKED_STATES_INL_H_

#include "class_root-inl.h"
#include "class_root.h"
#include "mirror/virtual_thread_frame.h"
#include "obj_ptr.h"
#include "object-inl.h"
#include "object.h"
#include "virtual_thread_parked_states.h"

namespace art HIDDEN {
namespace mirror {

inline ObjPtr<VirtualThreadParkedStates> VirtualThreadParkedStates::Alloc(Thread* self) {
  ObjPtr<Class> clazz = GetClassRoot<VirtualThreadParkedStates>();
  return ObjPtr<VirtualThreadParkedStates>::DownCast(clazz->AllocObject(self));
}

inline ObjPtr<ObjectArray<VirtualThreadFrame>> VirtualThreadParkedStates::GetFrames() {
  return GetFieldObject<ObjectArray<VirtualThreadFrame>>(FramesOffset());
}

template <bool kTransactionActive>
inline void VirtualThreadParkedStates::SetFrames(ObjPtr<ObjectArray<VirtualThreadFrame>> frames) {
  SetFieldObject<kTransactionActive>(FramesOffset(), frames);
}

}  // namespace mirror
}  // namespace art

#endif  // ART_RUNTIME_MIRROR_VIRTUAL_THREAD_PARKED_STATES_INL_H_
