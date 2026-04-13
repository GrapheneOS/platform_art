/*
 * Copyright (C) 2023 The Android Open Source Project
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

#include "NativeBridge7CriticalNative_lib.h"

#include <optional>
#include <string>

namespace android {

static bool g_legacy_get_trampoline_called = false;
static bool g_get_trampoline2_called = false;
static JNICallType g_jni_call_type = kJNICallTypeRegular;
static std::optional<std::string> g_shorty;

static bool g_get_trampoline_fn_ptr_called = false;
static JNICallType g_fn_ptr_jni_call_type = kJNICallTypeRegular;
static std::optional<std::string> g_fn_ptr_shorty;

void ResetTrampolineCalledState() {
  g_legacy_get_trampoline_called = false;
  g_get_trampoline2_called = false;
  g_jni_call_type = kJNICallTypeRegular;
  g_shorty.reset();
  g_get_trampoline_fn_ptr_called = false;
  g_fn_ptr_jni_call_type = kJNICallTypeRegular;
  g_fn_ptr_shorty.reset();
}

void SetLegacyGetTrampolineCalled() { g_legacy_get_trampoline_called = true; }

bool IsLegacyGetTrampolineCalled() { return g_legacy_get_trampoline_called; }

void SetGetTrampoline2Called(JNICallType jni_call_type, const char* shorty) {
  g_get_trampoline2_called = true;
  g_jni_call_type = jni_call_type;
  if (shorty != nullptr) {
    g_shorty = shorty;
  } else {
    g_shorty.reset();
  }
}

bool IsGetTrampoline2Called() { return g_get_trampoline2_called; }

JNICallType GetTrampoline2JNICallType() { return g_jni_call_type; }

const char* GetTrampoline2Shorty() { return g_shorty ? g_shorty->c_str() : nullptr; }

void SetGetTrampolineFnPtrCalled(JNICallType jni_call_type, const char* shorty) {
  g_get_trampoline_fn_ptr_called = true;
  g_fn_ptr_jni_call_type = jni_call_type;
  if (shorty != nullptr) {
    g_fn_ptr_shorty = shorty;
  } else {
    g_fn_ptr_shorty.reset();
  }
}

bool IsGetTrampolineFnPtrCalled() { return g_get_trampoline_fn_ptr_called; }

JNICallType GetTrampolineFnPtrJNICallType() { return g_fn_ptr_jni_call_type; }

const char* GetTrampolineFnPtrShorty() {
  return g_fn_ptr_shorty ? g_fn_ptr_shorty->c_str() : nullptr;
}

}  // namespace android
