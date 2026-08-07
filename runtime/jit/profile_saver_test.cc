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

#include "profile_saver.h"

#include <flag_macros.h>
#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "com_android_art_rw_flags.h"
#include "common_runtime_test.h"
#include "compiler_callbacks.h"
#include "jit/jit.h"
#include "profile/profile_compilation_info.h"

namespace art HIDDEN {

using Hotness = ProfileCompilationInfo::MethodHotness;

class ProfileSaverTest : public CommonRuntimeTest {
 public:
  void SetUpRuntimeOptions(RuntimeOptions *options) override {
    // Reset the callbacks so that the runtime doesn't think it's for AOT.
    callbacks_ = nullptr;
    CommonRuntimeTest::SetUpRuntimeOptions(options);
    // Enable profile saving and the jit.
    options->push_back(std::make_pair("-Xjitsaveprofilinginfo", nullptr));
    options->push_back(std::make_pair("-Xusejit:true", nullptr));
  }

  void PostRuntimeCreate() override {
    // Create a profile saver.
    Runtime* runtime = Runtime::Current();
    profile_saver_ = new ProfileSaver(
        runtime->GetJITOptions()->GetProfileSaverOptions(),
        runtime->GetJitCodeCache());
  }

  ProfileSaverTest() {
#ifdef ART_TARGET_ANDROID
    saved_prog_name_ = getprogname();
#endif
  }

  ~ProfileSaverTest() {
    if (profile_saver_ != nullptr) {
      delete profile_saver_;
    }
#ifdef ART_TARGET_ANDROID
    setprogname(saved_prog_name_);
#endif
  }

  ProfileCompilationInfo::ProfileSampleAnnotation GetProfileSampleAnnotation() {
    return profile_saver_->GetProfileSampleAnnotation();
  }

  Hotness::Flag AnnotateSampleFlags(uint32_t flags) {
    return profile_saver_->AnnotateSampleFlags(flags);
  }

  std::string mocked_process_name_;

  void SetProcessName(std::string_view name) {
#ifdef ART_TARGET_ANDROID
    static std::string prog_name_storage;
    prog_name_storage = name;
    setprogname(prog_name_storage.c_str());
#endif
    mocked_process_name_ = name;
  }

  std::string GetPerProcessProfileFilename(const std::string& filename) {
#ifdef ART_TARGET_ANDROID
    return ProfileSaver::GetPerProcessProfileFilename(filename, ProfileSaver::GetProcessName());
#else
    // On host, ProfileSaver::GetProcessName() is hardcoded to return "<host>", so we
    // bypass it and pass our mocked process name directly to test the string formatting.
    return ProfileSaver::GetPerProcessProfileFilename(filename, mocked_process_name_);
#endif
  }

 protected:
#ifdef ART_TARGET_ANDROID
  const char* saved_prog_name_ = nullptr;
#endif
  ProfileSaver* profile_saver_ = nullptr;
};

// Test profile saving operations for boot image.
class ProfileSaverForBootTest : public ProfileSaverTest {
 public:
  void SetUpRuntimeOptions(RuntimeOptions *options) override {
    ProfileSaverTest::SetUpRuntimeOptions(options);
    options->push_back(std::make_pair("-Xps-profile-boot-class-path", nullptr));
  }
};

TEST_F(ProfileSaverTest, GetProfileSampleAnnotation) {
  ASSERT_EQ(ProfileCompilationInfo::ProfileSampleAnnotation::kNone,
            GetProfileSampleAnnotation());
}

TEST_F(ProfileSaverForBootTest, GetProfileSampleAnnotationUnkown) {
  ProfileCompilationInfo::ProfileSampleAnnotation expected("unknown");
  ASSERT_EQ(expected, GetProfileSampleAnnotation());
}

TEST_F(ProfileSaverForBootTest, GetProfileSampleAnnotation) {
  Runtime::Current()->SetProcessPackageName("test.package");
  ProfileCompilationInfo::ProfileSampleAnnotation expected("test.package");
  ASSERT_EQ(expected, GetProfileSampleAnnotation());
}

TEST_F(ProfileSaverForBootTest, AnnotateSampleFlags) {
  Hotness::Flag expected_flag = Is64BitInstructionSet(Runtime::Current()->GetInstructionSet())
        ? Hotness::kFlag64bit
        : Hotness::kFlag32bit;
  Hotness::Flag actual = AnnotateSampleFlags(Hotness::kFlagHot);

  ASSERT_EQ(static_cast<Hotness::Flag>(expected_flag | Hotness::kFlagHot), actual);
}

TEST_F(ProfileSaverTest, AnnotateSampleFlags) {
  Hotness::Flag actual = AnnotateSampleFlags(Hotness::kFlagHot);

  ASSERT_EQ(Hotness::kFlagHot, actual);
}

TEST_F_WITH_FLAGS(ProfileSaverTest,
                  GetPerProcessProfileFilename,
                  REQUIRES_FLAGS_ENABLED(ACONFIG_FLAG(com::android::art::rw::flags,
                                                      per_process_profiles_and_app_images))) {
  // 1. Test basic custom process name.
  SetProcessName("my_process");
  EXPECT_EQ("/dir/base@my_process.prof", GetPerProcessProfileFilename("/dir/base.prof"));
  EXPECT_EQ("/dir/primary@my_process.prof", GetPerProcessProfileFilename("/dir/primary"));

  // 2. Test package prefix stripping
  SetProcessName("com.example.app:player");
  Runtime::Current()->SetProcessPackageName("com.example.app");
  EXPECT_EQ("/dir/base@%:player.prof", GetPerProcessProfileFilename("/dir/base.prof"));
  SetProcessName("com.example.app_player");
  EXPECT_EQ("/dir/base@%_player.prof", GetPerProcessProfileFilename("/dir/base.prof"));
  Runtime::Current()->SetProcessPackageName(nullptr);

  // 3. Test long process name exceeding 255 characters to verify hex hash truncation.
  std::string long_process_name(260, 'a');
  SetProcessName(long_process_name);
  std::string long_result = GetPerProcessProfileFilename("/dir/base.prof");
  std::string basename_result = android::base::Basename(long_result);
  EXPECT_LE(basename_result.size(), 255u);
  EXPECT_THAT(long_result, ::testing::MatchesRegex("^/dir/base@a+\\.[0-9a-f]{8}\\.prof$"));
}

TEST_F_WITH_FLAGS(ProfileSaverTest,
                  GetPerProcessProfileFilenameDisabled,
                  REQUIRES_FLAGS_DISABLED(ACONFIG_FLAG(com::android::art::rw::flags,
                                                       per_process_profiles_and_app_images))) {
  SetProcessName("my_process");
  EXPECT_EQ("/dir/base.prof", GetPerProcessProfileFilename("/dir/base.prof"));
}

TEST_F(ProfileSaverTest, GetProcessName) {
  SetProcessName("");
  if (ProfileSaver::GetProcessName() == "<host>") {
    EXPECT_EQ("<host>", ProfileSaver::GetProcessName());
    return;
  }

  Runtime::Current()->SetProcessPackageName("com.example.app");
  SetProcessName("com.example.app:player");
  EXPECT_EQ(":player", ProfileSaver::GetProcessName());

  SetProcessName("com.example.app");
  EXPECT_EQ("<default>", ProfileSaver::GetProcessName());

  SetProcessName("");
  EXPECT_EQ("<unknown>", ProfileSaver::GetProcessName());

  Runtime::Current()->SetProcessPackageName(nullptr);
}

}  // namespace art
