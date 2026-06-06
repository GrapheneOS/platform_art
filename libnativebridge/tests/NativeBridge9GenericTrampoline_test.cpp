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

#include "NativeBridge7CriticalNative_lib.h"
#include "NativeBridge9GenericTrampoline_lib.h"
#include "NativeBridgeTest.h"

namespace android {

TEST_F(NativeBridgeTest, V9_GenericTrampoline) {
  // Init
  ASSERT_TRUE(LoadNativeBridge(kNativeBridgeLibrary9, nullptr));
  ASSERT_TRUE(NativeBridgeAvailable());
  ASSERT_TRUE(PreInitializeNativeBridge(AppDataDir(), "isa"));
  ASSERT_TRUE(NativeBridgeAvailable());
  ASSERT_TRUE(InitializeNativeBridge(nullptr, nullptr));
  ASSERT_TRUE(NativeBridgeAvailable());

  ASSERT_EQ(NativeBridgeGetVersion(), 9U);

  // Test NativeBridgeGetTrampolineGeneric
  void* handle = reinterpret_cast<void*>(0x1234);
  const char* name = "test_func";
  const char* signature = "ip{JavaVM}p";
  UNUSED(NativeBridgeGetTrampolineGeneric(handle, name, signature));
  ASSERT_TRUE(WasGetTrampolineGenericCalledFor(handle, name, signature));
}

TEST_F(NativeBridgeTest, V9_GenericTrampolineFallback) {
  // Init with V7 bridge to test fallback
  ASSERT_TRUE(LoadNativeBridge(kNativeBridgeLibrary7, nullptr));
  ASSERT_TRUE(NativeBridgeAvailable());
  ASSERT_TRUE(PreInitializeNativeBridge(AppDataDir(), "isa"));
  ASSERT_TRUE(NativeBridgeAvailable());
  ASSERT_TRUE(InitializeNativeBridge(nullptr, nullptr));
  ASSERT_TRUE(NativeBridgeAvailable());

  ASSERT_EQ(NativeBridgeGetVersion(), 7U);

  // Test NativeBridgeGetTrampolineGeneric fallback
  void* handle = reinterpret_cast<void*>(0x1234);
  const char* name = "test_func";
  // Signature: int(JavaVM*, void*) -> Shorty: ILL
  const char* signature = "ip{JavaVM}p";

  ResetTrampolineCalledState();
  ASSERT_FALSE(IsGetTrampoline2Called());

  UNUSED(NativeBridgeGetTrampolineGeneric(handle, name, signature));

  ASSERT_TRUE(IsGetTrampoline2Called());
  EXPECT_EQ(GetTrampoline2JNICallType(), kJNICallTypeCriticalNative);
  EXPECT_STREQ(GetTrampoline2Shorty(), "ILL");

  // Test special function fallback
  ResetTrampolineCalledState();
  UNUSED(NativeBridgeGetTrampolineGeneric(handle, "JNI_OnLoad", signature));
  ASSERT_TRUE(IsGetTrampoline2Called());
  EXPECT_EQ(GetTrampoline2JNICallType(), kJNICallTypeCriticalNative);
  EXPECT_EQ(GetTrampoline2Shorty(), nullptr);

  // Test invalid signature fallback
  ResetTrampolineCalledState();
  EXPECT_EQ(NativeBridgeGetTrampolineGeneric(handle, name, "unknown"), nullptr);
  ASSERT_FALSE(IsGetTrampoline2Called());

  // Test signature with space (should be rejected)
  ResetTrampolineCalledState();
  EXPECT_EQ(NativeBridgeGetTrampolineGeneric(handle, name, "i p"), nullptr);
  ASSERT_FALSE(IsGetTrampoline2Called());
}

}  // namespace android
