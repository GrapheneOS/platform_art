/*
 * Copyright (C) 2015 The Android Open Source Project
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

#ifndef ART_LIBNATIVELOADER_INCLUDE_NATIVELOADER_NATIVE_LOADER_H_
#define ART_LIBNATIVELOADER_INCLUDE_NATIVELOADER_NATIVE_LOADER_H_

#include <stdbool.h>
#include <stdint.h>
#include "jni.h"
#if defined(__ANDROID__)
#include <android/dlext.h>
#endif

#ifdef __cplusplus
namespace android {

extern "C" {
#endif  // __cplusplus

#ifndef ANDROID_JNI_CALL_TYPE_DEFINED
#define ANDROID_JNI_CALL_TYPE_DEFINED
// Keep in sync with definition in
// art/libnativebridge/include/nativebridge/native_bridge.h. Duplication
// necessary since including one header into the other leads to issues in the
// libnativeloader prebuilt SDK.
enum JNICallType {
  kJNICallTypeRegular = 1,
  kJNICallTypeCriticalNative = 2,
};
#endif

// README: the char** error message parameter being passed
// to the methods below need to be freed through calling NativeLoaderFreeErrorMessage.
// It's the caller's responsibility to call that method.

__attribute__((visibility("default")))
void InitializeNativeLoader();

__attribute__((visibility("default"))) jstring CreateClassLoaderNamespace(
    JNIEnv* env, int32_t target_sdk_version, jobject class_loader, bool is_shared, jstring dex_path,
    jstring library_path, jstring permitted_path, jstring uses_library_list);

__attribute__((visibility("default"))) void* OpenNativeLibrary(
    JNIEnv* env, int32_t target_sdk_version, const char* path, jobject class_loader,
    const char* caller_location, jstring library_path, bool* needs_native_bridge, char** error_msg);

__attribute__((visibility("default"))) bool CloseNativeLibrary(void* handle,
                                                               const bool needs_native_bridge,
                                                               char** error_msg);

__attribute__((visibility("default"))) void NativeLoaderFreeErrorMessage(char* msg);

struct NativeLoaderNamespace;

/**
 * Resolves a JNI function from a native library.
 *
 * If the library is loaded in a bridged namespace (e.g., ARM code on an x86
 * device), this returns a trampoline function that handles the architecture
 * transition. Otherwise, it is equivalent to calling dlsym(handle, name).
 *
 * @param ns The namespace the library belongs to.
 * @param handle The handle of the native library (e.g., from OpenNativeLibrary).
 * @param name The name of the JNI function to find.
 * @param shorty The shorty descriptor of the function signature (e.g., "VII" for void(int, int)).
 * @param len The length of the shorty descriptor.
 * @param jni_call_type The type of JNI call (regular or critical native).
 * @return A pointer to the resolved JNI function or trampoline, or nullptr if not found.
 */
__attribute__((visibility("default"))) void* NativeLoaderGetJniTrampoline(
    struct NativeLoaderNamespace* ns,
    void* handle,
    const char* name,
    const char* shorty,
    uint32_t len,
    enum JNICallType jni_call_type);

/**
 * Resolves a generic native function (non-JNI) from a native library.
 *
 * If the library is loaded in a bridged namespace, this returns a trampoline
 * function that handles the architecture transition. Otherwise, it is
 * equivalent to calling dlsym(handle, name).
 *
 * @param ns The namespace the library belongs to.
 * @param handle The handle of the native library.
 * @param name The name of the function to find.
 * @param signature The signature of the function. The signature is a list of
 *                  type identifiers without spaces. The first identifier is
 *                  the return type, followed by parameter types.
 *                  Supported type identifiers:
 *                    v - void (return type only)
 *                    z - uint8_t
 *                    b - int8_t
 *                    s - int16_t
 *                    c - uint16_t
 *                    i - int32_t
 *                    l - int64_t
 *                    f - float
 *                    d - double
 *                    p - pointer (void*)
 *                  Pointer types can optionally include a type name in braces,
 *                  e.g., p{JavaVM}.
 * @return A pointer to the resolved function or trampoline, or nullptr if not found.
 */
__attribute__((visibility("default"))) void* NativeLoaderGetGenericTrampoline(
    struct NativeLoaderNamespace* ns, void* handle, const char* name, const char* signature);

#if defined(__ANDROID__)
// Look up linker namespace by class_loader. Returns nullptr if
// there is no namespace associated with the class_loader.
// TODO(b/79940628): move users to FindNativeLoaderNamespaceByClassLoader and remove this function.
__attribute__((visibility("default"))) struct android_namespace_t* FindNamespaceByClassLoader(
    JNIEnv* env, jobject class_loader);
// That version works with native bridge namespaces, but requires use of OpenNativeLibrary.
__attribute__((visibility("default"))) struct NativeLoaderNamespace*
FindNativeLoaderNamespaceByClassLoader(JNIEnv* env, jobject class_loader);
// Load library.  Unlinke OpenNativeLibrary above couldn't create namespace on demand, but does
// not require access to JNIEnv either.
__attribute__((visibility("default"))) void* OpenNativeLibraryInNamespace(
    struct NativeLoaderNamespace* ns, const char* path, bool* needs_native_bridge,
    char** error_msg);

__attribute__((visibility("default"))) bool IsNamespaceNativeBridged(
    const struct NativeLoaderNamespace* ns);
#endif

__attribute__((visibility("default")))
void ResetNativeLoader();

#ifdef __cplusplus
}  // extern "C"
}  // namespace android
#endif  // __cplusplus

#endif  // ART_LIBNATIVELOADER_INCLUDE_NATIVELOADER_NATIVE_LOADER_H_
