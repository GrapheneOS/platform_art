/*
 * Copyright (C) 2019 The Android Open Source Project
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

#include "nativebridge/native_bridge.h"
#define LOG_TAG "nativebridge"

#include <dlfcn.h>
#include <errno.h>
#include <string.h>

#include <log/log.h>

namespace android {

namespace {

void* GetLibHandle() {
  static void* handle = dlopen("libnativebridge.so", RTLD_NOW);
  LOG_FATAL_IF(handle == nullptr, "Failed to load libnativebridge.so: %s", dlerror());
  return handle;
}

template <typename FuncPtr>
FuncPtr GetFuncPtr(const char* function_name) {
  auto f = reinterpret_cast<FuncPtr>(dlsym(GetLibHandle(), function_name));
  LOG_FATAL_IF(f == nullptr, "Failed to get address of %s: %s", function_name, dlerror());
  return f;
}

#define GET_FUNC_PTR(name) GetFuncPtr<decltype(&(name))>(#name)

template <typename FuncPtr>
FuncPtr GetFuncPtrQuietly(const char* function_name) {
  return reinterpret_cast<FuncPtr>(dlsym(GetLibHandle(), function_name));
}

#define GET_FUNC_PTR_QUIETLY(name) GetFuncPtrQuietly<decltype(&(name))>(#name)

}  // namespace

bool NeedsNativeBridge(const char* instruction_set) {
  static auto f = GET_FUNC_PTR(NeedsNativeBridge);
  return f(instruction_set);
}

bool PreInitializeNativeBridge(const char* app_data_dir, const char* instruction_set) {
  static auto f = GET_FUNC_PTR(PreInitializeNativeBridge);
  return f(app_data_dir, instruction_set);
}

bool NativeBridgeAvailable() {
  static auto f = GET_FUNC_PTR(NativeBridgeAvailable);
  return f();
}

bool NativeBridgeInitialized() {
  static auto f = GET_FUNC_PTR(NativeBridgeInitialized);
  return f();
}

void* NativeBridgeGetTrampoline(void* handle, const char* name, const char* shorty, uint32_t len) {
  static auto f = GET_FUNC_PTR(NativeBridgeGetTrampoline);
  return f(handle, name, shorty, len);
}

void* NativeBridgeGetTrampolineGeneric(void* handle, const char* name, const char* signature) {
  static auto f = GET_FUNC_PTR(NativeBridgeGetTrampolineGeneric);
  return f(handle, name, signature);
}

const char* NativeBridgeGetError() {
  static auto f = GET_FUNC_PTR(NativeBridgeGetError);
  return f();
}

bool LoadNativeBridge(const char* native_bridge_library_filename,
                      const struct NativeBridgeRuntimeCallbacks* runtime_callbacks) {
  static auto f = GET_FUNC_PTR_QUIETLY(LoadNativeBridge);
  if (f == nullptr) {
    ALOGE("LoadNativeBridge is not supported by the loaded libnativebridge.so");
    return false;
  }
  return f(native_bridge_library_filename, runtime_callbacks);
}

void PreZygoteForkNativeBridge() {
  static auto f = GET_FUNC_PTR_QUIETLY(PreZygoteForkNativeBridge);
  if (f == nullptr) {
    ALOGE("PreZygoteForkNativeBridge is not supported by the loaded libnativebridge.so");
    return;
  }
  f();
}

bool InitializeNativeBridge(JNIEnv* env, const char* instruction_set) {
  static auto f = GET_FUNC_PTR_QUIETLY(InitializeNativeBridge);
  if (f == nullptr) {
    ALOGE("InitializeNativeBridge is not supported by the loaded libnativebridge.so");
    return false;
  }
  return f(env, instruction_set);
}

struct native_bridge_namespace_t* NativeBridgeCreateNamespace(
    const char* name,
    const char* ld_library_path,
    const char* default_library_path,
    uint64_t type,
    const char* permitted_when_isolated_path,
    struct native_bridge_namespace_t* parent_ns) {
  static auto f = GET_FUNC_PTR_QUIETLY(NativeBridgeCreateNamespace);
  if (f == nullptr) {
    ALOGE("NativeBridgeCreateNamespace is not supported by the loaded libnativebridge.so");
    return nullptr;
  }
  return f(
      name, ld_library_path, default_library_path, type, permitted_when_isolated_path, parent_ns);
}

bool NativeBridgeLinkNamespaces(struct native_bridge_namespace_t* from,
                                struct native_bridge_namespace_t* to,
                                const char* shared_libs_sonames) {
  static auto f = GET_FUNC_PTR_QUIETLY(NativeBridgeLinkNamespaces);
  if (f == nullptr) {
    ALOGE("NativeBridgeLinkNamespaces is not supported by the loaded libnativebridge.so");
    return false;
  }
  return f(from, to, shared_libs_sonames);
}

struct native_bridge_namespace_t* NativeBridgeGetExportedNamespace(const char* name) {
  static auto f = GET_FUNC_PTR_QUIETLY(NativeBridgeGetExportedNamespace);
  if (f == nullptr) {
    ALOGE("NativeBridgeGetExportedNamespace is not supported by the loaded libnativebridge.so");
    return nullptr;
  }
  return f(name);
}

void* NativeBridgeLoadLibraryExt(const char* libpath,
                                 int flag,
                                 struct native_bridge_namespace_t* ns) {
  static auto f = GET_FUNC_PTR_QUIETLY(NativeBridgeLoadLibraryExt);
  if (f == nullptr) {
    ALOGE("NativeBridgeLoadLibraryExt is not supported by the loaded libnativebridge.so");
    return nullptr;
  }
  return f(libpath, flag, ns);
}

int NativeBridgeUnloadLibrary(void* handle) {
  static auto f = GET_FUNC_PTR_QUIETLY(NativeBridgeUnloadLibrary);
  if (f == nullptr) {
    ALOGE("NativeBridgeUnloadLibrary is not supported by the loaded libnativebridge.so");
    return -1;
  }
  return f(handle);
}

bool NativeBridgeIsPathSupported(const char* path) {
  static auto f = GET_FUNC_PTR_QUIETLY(NativeBridgeIsPathSupported);
  if (f == nullptr) {
    ALOGE("NativeBridgeIsPathSupported is not supported by the loaded libnativebridge.so");
    return false;
  }
  return f(path);
}

#undef GET_FUNC_PTR
#undef GET_FUNC_PTR_QUIETLY

}  // namespace android
