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

#include "NativeBridge9GenericTrampoline_lib.h"

#include <cstring>

namespace android {

static void* g_handle = nullptr;
static const char* g_name = nullptr;
static const char* g_signature = nullptr;

void SetGetTrampolineGenericCalledFor(void* handle, const char* name, const char* signature) {
  g_handle = handle;
  g_name = name;
  g_signature = signature;
}

bool WasGetTrampolineGenericCalledFor(void* handle, const char* name, const char* signature) {
  return g_handle == handle &&
         ((g_name == nullptr && name == nullptr) ||
          (g_name != nullptr && name != nullptr && strcmp(g_name, name) == 0)) &&
         ((g_signature == nullptr && signature == nullptr) ||
          (g_signature != nullptr && signature != nullptr && strcmp(g_signature, signature) == 0));
}

}  // namespace android
