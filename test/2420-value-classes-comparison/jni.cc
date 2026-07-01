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

#include <jni.h>
#include "mirror/class.h"
#include "obj_ptr.h"
#include "scoped_thread_state_change-inl.h"
#include "thread.h"

namespace art {
namespace Test2420 {

extern "C" JNIEXPORT void JNICALL Java_Main_markAsValue(JNIEnv*, jclass, jclass target) {
  Thread* self = art::Thread::Current();
  ScopedObjectAccess soa(self);
  ObjPtr<art::mirror::Class> klass = self->DecodeJObject(target)->AsClass();
  klass->SetValueClass();
}

}  // namespace Test2420
}  // namespace art
