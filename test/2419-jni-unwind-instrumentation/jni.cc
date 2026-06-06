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
#include <iostream>

extern "C" JNIEXPORT void JNICALL Java_Main_nativeWaitAndThrow(JNIEnv* env, jclass clazz) {
  // 1. Call Main.startDeopt() to dynamically deoptimize this method
  // while this compiled JNI stub frame is still active on the stack.
  jmethodID start_deopt_id = env->GetStaticMethodID(clazz, "startDeopt", "()V");
  if (start_deopt_id == nullptr) {
    std::cerr << "Failed to find startDeopt method ID\n";
    return;
  }

  env->CallStaticVoidMethod(clazz, start_deopt_id);
  if (env->ExceptionCheck()) {
    std::cerr << "Exception in Main.startDeopt()\n";
    return;
  }

  // 2. Throw a RuntimeException which will trigger stack walking (unwinding)
  // back through our JNI stub frame which is now marked for deoptimization (GenericJNI).
  jclass ex_class = env->FindClass("java/lang/RuntimeException");
  if (ex_class == nullptr) {
    std::cerr << "Failed to find RuntimeException class\n";
    return;
  }

  env->ThrowNew(ex_class, "JNI Unwind Success");
}
