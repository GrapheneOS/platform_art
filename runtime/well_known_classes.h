/*
 * Copyright (C) 2012 The Android Open Source Project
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

#ifndef ART_RUNTIME_WELL_KNOWN_CLASSES_H_
#define ART_RUNTIME_WELL_KNOWN_CLASSES_H_

#include "base/locks.h"
#include "base/macros.h"
#include "jni.h"
#include "obj_ptr.h"
#include "read_barrier_option.h"

namespace art HIDDEN {

class ArtField;
class ArtMethod;

namespace mirror {
class Class;
}  // namespace mirror

namespace detail {

template <typename MemberType, MemberType** kMember>
struct ClassFromMember {
  template <ReadBarrierOption kReadBarrierOption = kWithReadBarrier>
  static ObjPtr<mirror::Class> Get() REQUIRES_SHARED(Locks::mutator_lock_);

  mirror::Class* operator->() const REQUIRES_SHARED(Locks::mutator_lock_);
};

template <typename MemberType, MemberType** kMember>
bool operator==(const ClassFromMember<MemberType, kMember> lhs, ObjPtr<mirror::Class> rhs)
    REQUIRES_SHARED(Locks::mutator_lock_);

template <typename MemberType, MemberType** kMember>
bool operator==(ObjPtr<mirror::Class> lhs, const ClassFromMember<MemberType, kMember> rhs)
    REQUIRES_SHARED(Locks::mutator_lock_);

template <typename MemberType, MemberType** kMember>
bool operator!=(const ClassFromMember<MemberType, kMember> lhs, ObjPtr<mirror::Class> rhs)
    REQUIRES_SHARED(Locks::mutator_lock_);

template <typename MemberType, MemberType** kMember>
bool operator!=(ObjPtr<mirror::Class> lhs, const ClassFromMember<MemberType, kMember> rhs)
    REQUIRES_SHARED(Locks::mutator_lock_);

}  // namespace detail

// Various classes used in JNI. We cache them so we don't have to keep looking them up.

struct EXPORT WellKnownClasses {
 public:
  // Run before native methods are registered.
  static void Init(JNIEnv* env);
  // Run after native methods are registered.
  static void LateInit(JNIEnv* env);

  static void Clear();

  static void HandleJniIdTypeChange(JNIEnv* env);

  static void InitStringInit(ObjPtr<mirror::Class> string_class,
                             ObjPtr<mirror::Class> string_builder_class)
      REQUIRES_SHARED(Locks::mutator_lock_);
  static ArtMethod* StringInitToStringFactory(ArtMethod* method);
  static uint32_t StringInitToEntryPoint(ArtMethod* method);

  static ObjPtr<mirror::Class> ToClass(jclass global_jclass) REQUIRES_SHARED(Locks::mutator_lock_);

 private:
  static void InitFieldsAndMethodsOnly(JNIEnv* env);

  template <ArtMethod** kMethod>
  using ClassFromMethod = detail::ClassFromMember<ArtMethod, kMethod>;

 public:
  static jclass dalvik_annotation_optimization_CriticalNative;
  static jclass dalvik_annotation_optimization_FastNative;
  static jclass dalvik_annotation_optimization_NeverCompile;
  static jclass dalvik_annotation_optimization_NeverInline;
  static jclass dalvik_system_VirtualThreadFrame__array;
  static jclass java_lang_annotation_Annotation__array;
  static jclass java_lang_ClassValue;
  static jclass java_lang_Record;
  static jclass java_lang_reflect_Parameter__array;
  static jclass java_lang_StringFactory;
  static jclass java_lang_Void;
  static jclass java_util_concurrent_atomic_AIFU;
  static jclass java_util_concurrent_atomic_ALFU;
  static jclass java_util_concurrent_atomic_ARFU;
  static jclass jdk_internal_misc_Unsafe;
  static jclass libcore_reflect_AnnotationMember__array;
  static jclass sun_misc_Unsafe;

  static ArtMethod* dalvik_system_BaseDexClassLoader_getLdLibraryPath;
  static ArtMethod* dalvik_system_DelegateLastClassLoader_init;  // Only for the declaring class.
  static ArtMethod* dalvik_system_DexClassLoader_init;  // Only for the declaring class.
  static ArtMethod* dalvik_system_DexFile_init;  // Only for the declaring class.
  static ArtMethod* dalvik_system_DexPathList_init;  // Only for the declaring class.
  static ArtMethod* dalvik_system_DexPathList__Element_init;  // Only for the declaring class.
  static ArtMethod* dalvik_system_InMemoryDexClassLoader_init;  // Only for the declaring class.
  static ArtMethod* dalvik_system_PathClassLoader_init;  // Only for the declaring class.
  static ArtMethod* dalvik_system_VMRuntime_hiddenApiUsed;
  static ArtMethod* dalvik_system_VirtualThreadParkedStates_init;  // Only for the declaring class.
  static ArtMethod* java_lang_Boolean_valueOf;
  static ArtMethod* java_lang_BootClassLoader_init;  // Only for the declaring class.
  static ArtMethod* java_lang_Byte_valueOf;
  static ArtMethod* java_lang_Byte_ByteCache_init;  // Only for the declaring class.
  static ArtMethod* java_lang_Character_valueOf;
  static ArtMethod* java_lang_Character_CharacterCache_init;  // Only for the declaring class.
  static ArtMethod* java_lang_ClassLoader_loadClass;
  static ArtMethod* java_lang_ClassNotFoundException_init;
  static ArtMethod* java_lang_Daemons_start;
  static ArtMethod* java_lang_Daemons_stop;
  static ArtMethod* java_lang_Daemons_waitForDaemonStart;
  static ArtMethod* java_lang_Double_doubleToRawLongBits;
  static ArtMethod* java_lang_Double_valueOf;
  static ArtMethod* java_lang_Error_init;  // Only for the declaring class.
  static ArtMethod* java_lang_Float_floatToRawIntBits;
  static ArtMethod* java_lang_Float_valueOf;
  static ArtMethod* java_lang_IllegalAccessError_init;  // Only for the declaring class.
  static ArtMethod* java_lang_Integer_valueOf;
  static ArtMethod* java_lang_Integer_IntegerCache_init;  // Only for the declaring class.
  static ArtMethod* java_lang_Long_valueOf;
  static ArtMethod* java_lang_Long_LongCache_init;  // Only for the declaring class.
  static ArtMethod* java_lang_NoClassDefFoundError_init;  // Only for the declaring class.
  static ArtMethod* java_lang_OutOfMemoryError_init;  // Only for the declaring class.
  static ArtMethod* java_lang_Runnable_run;
  static ArtMethod* java_lang_Runtime_nativeLoad;
  static ArtMethod* java_lang_RuntimeException_init;  // Only for the declaring class.
  static ArtMethod* java_lang_Short_valueOf;
  static ArtMethod* java_lang_Short_ShortCache_init;  // Only for the declaring class.
  static ArtMethod* java_lang_StackOverflowError_init;  // Only for the declaring class.
  static ArtMethod* java_lang_String_charAt;
  static ArtMethod* java_lang_System_identityHashCode;  // Only for the declaring class.
  static ArtMethod* java_lang_Thread_dispatchUncaughtException;
  static ArtMethod* java_lang_Thread_init;
  static ArtMethod* java_lang_Thread_parkVirtualInternal;
  static ArtMethod* java_lang_Thread_run;
  static ArtMethod* java_lang_ThreadGroup_add;
  static ArtMethod* java_lang_ThreadGroup_threadTerminated;
  static ArtMethod* java_lang_invoke_MethodHandle_asType;
  static ArtMethod* java_lang_invoke_MethodHandle_invokeExact;
  static ArtMethod* java_lang_invoke_MethodHandleImpl_fieldInit;
  static ArtMethod* java_lang_invoke_MethodHandleImpl_init;
  static ArtMethod* java_lang_invoke_MethodHandles_lookup;
  static ArtMethod* java_lang_invoke_MethodHandles_makeIdentity;
  static ArtMethod* java_lang_invoke_MethodHandles_Lookup_findConstructor;
  static ArtMethod* java_lang_invoke_MethodType_makeImpl;
  static ArtMethod* java_lang_ref_FinalizerReference_add;
  static ArtMethod* java_lang_ref_ReferenceQueue_add;
  static ArtMethod* java_lang_reflect_InvocationTargetException_init;
  static ArtMethod* java_lang_reflect_Parameter_init;
  static ArtMethod* java_lang_reflect_Proxy_init;
  static ArtMethod* java_lang_reflect_Proxy_invoke;
  static ArtMethod* java_nio_Buffer_isDirect;
  static ArtMethod* java_nio_DirectByteBuffer_init;
  static ArtMethod* java_util_Collections_emptyList;  // Only for the declaring class.
  // Only for the declaring class.
  static ArtMethod* java_util_concurrent_ThreadLocalRandom_current;
  static ArtMethod* java_util_function_Consumer_accept;
  // Only for the declaring class.
  static ArtMethod* jdk_internal_foreign_NativeMemorySegmentImpl_isNative;
  static ArtMethod* jdk_internal_math_DoubleToDecimal_toString;
  static ArtMethod* jdk_internal_math_FloatToDecimal_toString;
  static ArtMethod* jdk_internal_vm_Continuation_doYieldNative;
  static ArtMethod* jdk_internal_vm_Continuation_enter;
  static ArtMethod* jdk_internal_vm_Continuation_enterSpecial;
  static ArtMethod* libcore_reflect_AnnotationFactory_createAnnotation;
  static ArtMethod* libcore_reflect_AnnotationMember_init;
  static ArtMethod* libcore_util_EmptyArray_init;  // Only for the declaring class.
  static ArtMethod* org_apache_harmony_dalvik_ddmc_DdmServer_broadcast;
  static ArtMethod* org_apache_harmony_dalvik_ddmc_DdmServer_dispatch;

  static ArtField* dalvik_system_BaseDexClassLoader_pathList;
  static ArtField* dalvik_system_BaseDexClassLoader_sharedLibraryLoaders;
  static ArtField* dalvik_system_BaseDexClassLoader_sharedLibraryLoadersAfter;
  static ArtField* dalvik_system_DexFile_cookie;
  static ArtField* dalvik_system_DexFile_fileName;
  static ArtField* dalvik_system_DexPathList_dexElements;
  static ArtField* dalvik_system_DexPathList__Element_dexFile;
  static ArtField* dalvik_system_VMRuntime_nonSdkApiUsageConsumer;
  static ArtField* dalvik_system_VirtualThreadParkedStates_frames;
  static ArtField* java_io_FileDescriptor_descriptor;
  static ArtField* java_lang_invoke_MethodHandle_type;
  static ArtField* java_lang_ref_Reference_disableIntrinsic;
  static ArtField* java_lang_ref_Reference_slowPathEnabled;
  static ArtField* java_lang_ClassLoader_parent;
  static ArtField* java_lang_Object_shadowKlass;
  static ArtField* java_lang_String_EMPTY;
  static ArtField* java_lang_System_in;
  static ArtField* java_lang_System_out;
  static ArtField* java_lang_System_err;
  static ArtField* java_lang_Thread_cont;
  static ArtField* java_lang_Thread_parkBlocker;
  static ArtField* java_lang_Thread_daemon;
  static ArtField* java_lang_Thread_group;
  static ArtField* java_lang_Thread_lock;
  static ArtField* java_lang_Thread_name;
  static ArtField* java_lang_Thread_niceness;
  static ArtField* java_lang_Thread_nativePeer;
  static ArtField* java_lang_Thread_priority;
  static ArtField* java_lang_Thread_systemDaemon;
  static ArtField* java_lang_Thread_target;
  static ArtField* java_lang_Thread_unparkedBeforeStart;
  static ArtField* java_lang_ThreadGroup_groups;
  static ArtField* java_lang_ThreadGroup_ngroups;
  static ArtField* java_lang_ThreadGroup_mainThreadGroup;
  static ArtField* java_lang_ThreadGroup_name;
  static ArtField* java_lang_ThreadGroup_parent;
  static ArtField* java_lang_ThreadGroup_systemThreadGroup;
  static ArtField* java_lang_Throwable_cause;
  static ArtField* java_lang_Throwable_detailMessage;
  static ArtField* java_lang_Throwable_stackTrace;
  static ArtField* java_lang_Throwable_stackState;
  static ArtField* java_lang_Throwable_suppressedExceptions;
  static ArtField* java_nio_Buffer_address;
  static ArtField* java_nio_Buffer_capacity;
  static ArtField* java_nio_Buffer_elementSizeShift;
  static ArtField* java_nio_Buffer_limit;
  static ArtField* java_nio_Buffer_position;
  static ArtField* java_nio_ByteBuffer_hb;
  static ArtField* java_nio_ByteBuffer_isReadOnly;
  static ArtField* java_nio_ByteBuffer_offset;
  static ArtField* jdk_internal_foreign_NativeMemorySegmentImpl_min;
  static ArtField* jdk_internal_foreign_AbstractMemorySegmentImpl_length;
  static ArtField* jdk_internal_foreign_AbstractMemorySegmentImpl_readOnly;
  static ArtField* java_util_Collections_EMPTY_LIST;
  static ArtField* java_util_concurrent_ThreadLocalRandom_seeder;
  static ArtField* jdk_internal_vm_Continuation_virtualThreadContext;
  static ArtField* libcore_util_EmptyArray_STACK_TRACE_ELEMENT;
  static ArtField* org_apache_harmony_dalvik_ddmc_Chunk_data;
  static ArtField* org_apache_harmony_dalvik_ddmc_Chunk_length;
  static ArtField* org_apache_harmony_dalvik_ddmc_Chunk_offset;
  static ArtField* org_apache_harmony_dalvik_ddmc_Chunk_type;

  static ArtField* java_lang_Boolean_FALSE;
  static ArtField* java_lang_Boolean_TRUE;
  static ArtField* java_lang_Byte_ByteCache_cache;
  static ArtField* java_lang_Character_CharacterCache_cache;
  static ArtField* java_lang_Short_ShortCache_cache;
  static ArtField* java_lang_Integer_IntegerCache_cache;
  static ArtField* java_lang_Long_LongCache_cache;

  static ArtField* java_lang_Boolean_value;
  static ArtField* java_lang_Float_value;
  static ArtField* java_lang_Double_value;
  static ArtField* java_lang_Byte_value;
  static ArtField* java_lang_Character_value;
  static ArtField* java_lang_Short_value;
  static ArtField* java_lang_Integer_value;
  static ArtField* java_lang_Long_value;

  static constexpr ClassFromMethod<&dalvik_system_BaseDexClassLoader_getLdLibraryPath>
      dalvik_system_BaseDexClassLoader;
  static constexpr ClassFromMethod<&dalvik_system_DelegateLastClassLoader_init>
      dalvik_system_DelegateLastClassLoader;
  static constexpr ClassFromMethod<&dalvik_system_DexClassLoader_init>
      dalvik_system_DexClassLoader;
  static constexpr ClassFromMethod<&dalvik_system_DexFile_init> dalvik_system_DexFile;
  static constexpr ClassFromMethod<&dalvik_system_DexPathList_init> dalvik_system_DexPathList;
  static constexpr ClassFromMethod<&dalvik_system_DexPathList__Element_init>
      dalvik_system_DexPathList__Element;
  static constexpr ClassFromMethod<&dalvik_system_InMemoryDexClassLoader_init>
      dalvik_system_InMemoryDexClassLoader;
  static constexpr ClassFromMethod<&dalvik_system_PathClassLoader_init>
      dalvik_system_PathClassLoader;
  static constexpr ClassFromMethod<&dalvik_system_VMRuntime_hiddenApiUsed>
      dalvik_system_VMRuntime;
  static constexpr ClassFromMethod<&dalvik_system_VirtualThreadParkedStates_init>
      dalvik_system_VirtualThreadParkedStates;
  static constexpr ClassFromMethod<&java_lang_BootClassLoader_init> java_lang_BootClassLoader;
  static constexpr ClassFromMethod<&java_lang_ClassLoader_loadClass> java_lang_ClassLoader;
  static constexpr ClassFromMethod<&java_lang_Daemons_start> java_lang_Daemons;
  static constexpr ClassFromMethod<&java_lang_Error_init> java_lang_Error;
  static constexpr ClassFromMethod<&java_lang_IllegalAccessError_init>
      java_lang_IllegalAccessError;
  static constexpr ClassFromMethod<&java_lang_NoClassDefFoundError_init>
      java_lang_NoClassDefFoundError;
  static constexpr ClassFromMethod<&java_lang_OutOfMemoryError_init> java_lang_OutOfMemoryError;
  static constexpr ClassFromMethod<&java_lang_RuntimeException_init> java_lang_RuntimeException;
  static constexpr ClassFromMethod<&java_lang_StackOverflowError_init>
      java_lang_StackOverflowError;
  static constexpr ClassFromMethod<&java_lang_System_identityHashCode> java_lang_System;
  static constexpr ClassFromMethod<&java_lang_Thread_init> java_lang_Thread;
  static constexpr ClassFromMethod<&java_lang_ThreadGroup_add> java_lang_ThreadGroup;
  static constexpr ClassFromMethod<&java_lang_invoke_MethodHandle_invokeExact>
      java_lang_invoke_MethodHandle;
  static constexpr ClassFromMethod<&java_lang_invoke_MethodType_makeImpl>
      java_lang_invoke_MethodType;
  static constexpr ClassFromMethod<&java_lang_reflect_InvocationTargetException_init>
      java_lang_reflect_InvocationTargetException;
  static constexpr ClassFromMethod<&java_lang_reflect_Parameter_init>
      java_lang_reflect_Parameter;
  static constexpr ClassFromMethod<&java_nio_Buffer_isDirect> java_nio_Buffer;
  static constexpr ClassFromMethod<&java_util_Collections_emptyList> java_util_Collections;
  static constexpr ClassFromMethod<&java_util_concurrent_ThreadLocalRandom_current>
      java_util_concurrent_ThreadLocalRandom;
  static constexpr ClassFromMethod<&libcore_util_EmptyArray_init>
      libcore_util_EmptyArray;

  static constexpr ClassFromMethod<&java_lang_Byte_ByteCache_init> java_lang_Byte_ByteCache;
  static constexpr ClassFromMethod<&java_lang_Character_CharacterCache_init>
      java_lang_Character_CharacterCache;
  static constexpr ClassFromMethod<&java_lang_Short_ShortCache_init> java_lang_Short_ShortCache;
  static constexpr ClassFromMethod<&java_lang_Integer_IntegerCache_init>
      java_lang_Integer_IntegerCache;
  static constexpr ClassFromMethod<&java_lang_Long_LongCache_init> java_lang_Long_LongCache;
  static constexpr ClassFromMethod<&jdk_internal_foreign_NativeMemorySegmentImpl_isNative>
      jdk_internal_foreign_NativeMemorySegmentImpl;
  static constexpr ClassFromMethod<&jdk_internal_vm_Continuation_enter>
      jdk_internal_vm_Continuation;

  static constexpr ClassFromMethod<&java_lang_Boolean_valueOf> java_lang_Boolean;
  static constexpr ClassFromMethod<&java_lang_Byte_valueOf> java_lang_Byte;
  static constexpr ClassFromMethod<&java_lang_Character_valueOf> java_lang_Character;
  static constexpr ClassFromMethod<&java_lang_Short_valueOf> java_lang_Short;
  static constexpr ClassFromMethod<&java_lang_Integer_valueOf> java_lang_Integer;
  static constexpr ClassFromMethod<&java_lang_Float_valueOf> java_lang_Float;
  static constexpr ClassFromMethod<&java_lang_Long_valueOf> java_lang_Long;
  static constexpr ClassFromMethod<&java_lang_Double_valueOf> java_lang_Double;

  static constexpr int8_t kByteCacheMinValue = -128;
  static constexpr int8_t kByteCacheMaxValue = 127;
  static constexpr uint16_t kCharacterCacheMinValue = 0u;
  static constexpr uint16_t kCharacterCacheMaxValue = 127u;
  static constexpr int32_t kIntegerCacheMinValue = -128;
  static constexpr int32_t kIntegerCacheMaxValue = 127;
  static constexpr int64_t kLongCacheMinValue = -128;
  static constexpr int64_t kLongCacheMaxValue = 127;
  static constexpr int16_t kShortCacheMinValue = -128;
  static constexpr int16_t kShortCacheMaxValue = 127;
};

}  // namespace art

#endif  // ART_RUNTIME_WELL_KNOWN_CLASSES_H_
