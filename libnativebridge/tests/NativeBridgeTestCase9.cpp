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

// An implementation of the native-bridge interface for testing.

#include "NativeBridge9GenericTrampoline_lib.h"
#include "nativebridge/native_bridge.h"

// NativeBridgeCallbacks implementations
extern "C" bool native_bridge9_initialize(
    const android::NativeBridgeRuntimeCallbacks* /* art_cbs */,
    const char* /* app_code_cache_dir */,
    const char* /* isa */) {
  return true;
}

extern "C" void* native_bridge9_loadLibrary(const char* /* libpath */, int /* flag */) {
  return nullptr;
}

extern "C" void* native_bridge9_getTrampoline(void* /* handle */,
                                              const char* /* name */,
                                              const char* /* shorty */,
                                              uint32_t /* len */) {
  return nullptr;
}

extern "C" void* native_bridge9_getTrampoline2(void* /* handle */,
                                               const char* /* name */,
                                               const char* /* shorty */,
                                               uint32_t /* len */,
                                               android::JNICallType /* jni_call_type */) {
  return nullptr;
}

extern "C" void* native_bridge9_getTrampolineForFunctionPointer(
    const void* /* method */,
    const char* /* shorty */,
    uint32_t /* len */,
    android::JNICallType /* jni_call_type */) {
  return nullptr;
}

extern "C" bool native_bridge9_isSupported(const char* /* libpath */) { return false; }

extern "C" const struct android::NativeBridgeRuntimeValues* native_bridge9_getAppEnv(
    const char* /* abi */) {
  return nullptr;
}

extern "C" bool native_bridge9_isCompatibleWith(uint32_t version) {
  // For testing, allow 1-9, but disallow 10+.
  return version <= 9;
}

extern "C" android::NativeBridgeSignalHandlerFn native_bridge9_getSignalHandler(int /* signal */) {
  return nullptr;
}

extern "C" int native_bridge9_unloadLibrary(void* /* handle */) { return 0; }

extern "C" const char* native_bridge9_getError() { return nullptr; }

extern "C" bool native_bridge9_isPathSupported(const char* /* path */) { return true; }

extern "C" android::native_bridge_namespace_t* native_bridge9_createNamespace(
    const char* /* name */,
    const char* /* ld_library_path */,
    const char* /* default_library_path */,
    uint64_t /* type */,
    const char* /* permitted_when_isolated_path */,
    android::native_bridge_namespace_t* /* parent_ns */) {
  return nullptr;
}

extern "C" bool native_bridge9_linkNamespaces(android::native_bridge_namespace_t* /* from */,
                                              android::native_bridge_namespace_t* /* to */,
                                              const char* /* shared_libs_soname */) {
  return true;
}

extern "C" void* native_bridge9_loadLibraryExt(const char* /* libpath */,
                                               int /* flag */,
                                               android::native_bridge_namespace_t* /* ns */) {
  return nullptr;
}

extern "C" android::native_bridge_namespace_t* native_bridge9_getVendorNamespace() {
  return nullptr;
}

extern "C" android::native_bridge_namespace_t* native_bridge9_getExportedNamespace(
    const char* /* name */) {
  return nullptr;
}

extern "C" bool native_bridge9_isNativeBridgeFunctionPointer(const void* /* ptr */) {
  return false;
}

extern "C" void native_bridge9_preZygoteFork() {}

extern "C" void* native_bridge9_getTrampolineGeneric(void* handle,
                                                     const char* name,
                                                     const char* signature) {
  android::SetGetTrampolineGenericCalledFor(handle, name, signature);
  return nullptr;
}

android::NativeBridgeCallbacks NativeBridgeItf{
    // v1
    .version = 9,
    .initialize = &native_bridge9_initialize,
    .loadLibrary = &native_bridge9_loadLibrary,
    .getTrampoline = &native_bridge9_getTrampoline,
    .isSupported = &native_bridge9_isSupported,
    .getAppEnv = &native_bridge9_getAppEnv,
    // v2
    .isCompatibleWith = &native_bridge9_isCompatibleWith,
    .getSignalHandler = &native_bridge9_getSignalHandler,
    // v3
    .unloadLibrary = &native_bridge9_unloadLibrary,
    .getError = &native_bridge9_getError,
    .isPathSupported = &native_bridge9_isPathSupported,
    .unused_initAnonymousNamespace = nullptr,
    .createNamespace = &native_bridge9_createNamespace,
    .linkNamespaces = &native_bridge9_linkNamespaces,
    .loadLibraryExt = &native_bridge9_loadLibraryExt,
    // v4
    &native_bridge9_getVendorNamespace,
    // v5
    &native_bridge9_getExportedNamespace,
    // v6
    &native_bridge9_preZygoteFork,
    // v7
    &native_bridge9_getTrampoline2,
    &native_bridge9_getTrampolineForFunctionPointer,
    // v8
    &native_bridge9_isNativeBridgeFunctionPointer,
    // v9
    &native_bridge9_getTrampolineGeneric,
};
