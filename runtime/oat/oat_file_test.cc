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

#include "oat_file-inl.h"

#include <dlfcn.h>

#include <algorithm>
#include <cstring>
#include <functional>
#include <limits>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "android-base/scopeguard.h"
#include "base/file_utils.h"
#include "base/os.h"
#include "common_runtime_test.h"
#include "dex/art_dex_file_loader.h"
#include "dex/class_accessor-inl.h"
#include "dexopt_test.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include "oat.h"
#include "profile/profile_compilation_info.h"
#include "scoped_thread_state_change-inl.h"
#include "vdex_file.h"

namespace art HIDDEN {

using ::testing::HasSubstr;

using std::string_view_literals::operator""sv;

// Returns the offset of the first dex file in the vdex file.
static void GetFirstDexFileOffset(const std::string& vdex_filename, /*out*/ size_t* offset) {
  std::string error_msg;
  std::unique_ptr<VdexFile> vdex_file =
      VdexFile::Open(vdex_filename, /*low_4gb=*/false, &error_msg);
  ASSERT_NE(vdex_file, nullptr) << error_msg;
  const uint8_t* ptr = vdex_file->GetNextDexFileData(/*cursor=*/nullptr, /*dex_file_index=*/0);
  ASSERT_NE(ptr, nullptr) << "No dex code in vdex";
  ASSERT_GE(ptr, vdex_file->Begin());
  ASSERT_LT(ptr, vdex_file->End());
  *offset = ptr - vdex_file->Begin();
}

class OatFileTest : public DexoptTest {
 protected:
  // Compiles a dex source into an OatFile and opens it.
  std::unique_ptr<OatFile> CompileAndOpenOat(
      const std::string& dex_src,
      const std::string& test_name,
      CompilerFilter::Filter filter = CompilerFilter::kSpeed,
      const std::vector<std::string>& extra_args = {}) {
    std::string dex_location = GetScratchDir() + "/" + test_name + ".jar";
    if (dex_src != dex_location) {
      Copy(dex_src, dex_location);
    }

    std::string oat_location;
    std::string error_msg;
    if (!OatFileAssistant::DexLocationToOatFilename(
            dex_location, kRuntimeISA, &oat_location, &error_msg)) {
      LOG(ERROR) << error_msg;
      return nullptr;
    }

    GenerateOatForTest(dex_location,
                       oat_location,
                       filter,
                       /*with_alternate_image=*/false,
                       /*compilation_reason=*/nullptr,
                       extra_args);

    std::unique_ptr<OatFile> odex_file(OatFile::Open(/*zip_fd=*/-1,
                                                     oat_location,
                                                     oat_location,
                                                     /*executable=*/false,
                                                     /*low_4gb=*/false,
                                                     dex_location,
                                                     &error_msg));
    if (odex_file == nullptr) {
      LOG(ERROR) << error_msg;
    }
    return odex_file;
  }

  // Compiles a dex source into an OatFile with a profile populated with `method_flags` and opens it.
  std::unique_ptr<OatFile> CompileAndOpenOatWithProfile(
      const std::string& dex_src,
      const std::string& test_name,
      uint32_t method_flags) {
    return CompileAndOpenOatWithProfile(
        dex_src, test_name, [method_flags](const MethodReference&) { return method_flags; });
  }

  // Compiles a dex source into an OatFile with a profile populated by `method_flag_fn` and opens it.
  std::unique_ptr<OatFile> CompileAndOpenOatWithProfile(
      const std::string& dex_src,
      const std::string& test_name,
      const std::function<uint32_t()>& method_flag_fn) {
    return CompileAndOpenOatWithProfile(
        dex_src, test_name, [&method_flag_fn](const MethodReference&) { return method_flag_fn(); });
  }

  // Compiles a dex source into an OatFile with a profile populated by `method_flag_fn` accepting a MethodReference and opens it.
  std::unique_ptr<OatFile> CompileAndOpenOatWithProfile(
      const std::string& dex_src,
      const std::string& test_name,
      const std::function<uint32_t(const MethodReference&)>& method_flag_fn) {
    std::string dex_location = GetScratchDir() + "/" + test_name + ".jar";
    if (dex_src != dex_location) {
      Copy(dex_src, dex_location);
    }

    std::string error_msg;
    std::vector<std::unique_ptr<const DexFile>> opened_dex_files;
    ArtDexFileLoader dex_file_loader(dex_location);
    if (!dex_file_loader.Open(
            dex_location, /*verify=*/true, /*verify_checksum=*/true, &error_msg, &opened_dex_files)) {
      LOG(ERROR) << error_msg;
      return nullptr;
    }

    ScratchFile profile_file;
    ProfileCompilationInfo profile;
    for (const std::unique_ptr<const DexFile>& dex_file : opened_dex_files) {
      for (ClassAccessor accessor : dex_file->GetClasses()) {
        for (const ClassAccessor::Method& method : accessor.GetMethods()) {
          if (method.GetCodeItem() == nullptr) {
            continue;
          }
          MethodReference method_ref(dex_file.get(), method.GetIndex());
          uint32_t flags = method_flag_fn(method_ref);
          if (flags != 0) {
            profile.AddMethod(
                ProfileMethodInfo(method_ref),
                static_cast<ProfileCompilationInfo::MethodHotness::Flag>(flags));
          }
        }
      }
    }
    profile.Save(profile_file.GetFile()->Fd());
    if (profile_file.GetFile()->Flush() != 0) {
      return nullptr;
    }

    return CompileAndOpenOat(
        dex_location,
        test_name,
        CompilerFilter::kSpeedProfile,
        {"--profile-file=" + profile_file.GetFilename()});
  }

  static void CheckMadviseRegions(const OatFile& odex_file,
                                  bool only_startup,
                                  size_t expected_first_region_size) {
    std::vector<OatFile::MadviseRegion> regions =
        odex_file.GetMadviseRegions(only_startup);
    ASSERT_GE(regions.size(), 1u);
    EXPECT_EQ(odex_file.Begin(), regions[0].begin);
    EXPECT_EQ(expected_first_region_size, regions[0].size);

    if (only_startup &&
        CompilerFilter::IsAotCompilationEnabled(odex_file.GetCompilerFilter()) &&
        odex_file.DataImgRelRoBegin() != nullptr &&
        odex_file.DataImgRelRoEnd() > odex_file.DataImgRelRoBegin()) {
      ASSERT_EQ(2u, regions.size());
      EXPECT_EQ(odex_file.DataImgRelRoBegin(), regions[1].begin);
      EXPECT_EQ(static_cast<size_t>(odex_file.DataImgRelRoEnd() - odex_file.DataImgRelRoBegin()),
                regions[1].size);
    } else {
      EXPECT_EQ(1u, regions.size());
    }
  }
};

TEST_F(OatFileTest, LoadOat) {
  std::string dex_location = GetScratchDir() + "/LoadOat.jar";

  Copy(GetDexSrc1(), dex_location);
  GenerateOatForTest(dex_location.c_str(), CompilerFilter::kSpeed);

  std::string oat_location;
  std::string error_msg;
  ASSERT_TRUE(OatFileAssistant::DexLocationToOatFilename(
      dex_location, kRuntimeISA, &oat_location, &error_msg))
      << error_msg;
  std::unique_ptr<OatFile> odex_file(OatFile::Open(/*zip_fd=*/-1,
                                                   oat_location,
                                                   oat_location,
                                                   /*executable=*/false,
                                                   /*low_4gb=*/false,
                                                   dex_location,
                                                   &error_msg));
  ASSERT_TRUE(odex_file.get() != nullptr);
}

TEST_F(OatFileTest, ChangingMultiDexUncompressed) {
  std::string dex_location = GetScratchDir() + "/MultiDexUncompressedAligned.jar";

  Copy(GetTestDexFileName("MultiDexUncompressedAligned"), dex_location);
  GenerateOatForTest(dex_location.c_str(), CompilerFilter::kVerify);

  std::string oat_location;
  std::string error_msg;
  ASSERT_TRUE(OatFileAssistant::DexLocationToOatFilename(
      dex_location, kRuntimeISA, &oat_location, &error_msg))
      << error_msg;

  // Ensure we can load that file. Just a precondition.
  {
    std::unique_ptr<OatFile> odex_file(OatFile::Open(/*zip_fd=*/-1,
                                                     oat_location,
                                                     oat_location,
                                                     /*executable=*/false,
                                                     /*low_4gb=*/false,
                                                     dex_location,
                                                     &error_msg));
    ASSERT_TRUE(odex_file != nullptr);
    ASSERT_EQ(2u, odex_file->GetOatDexFiles().size());
  }

  // Now replace the source.
  Copy(GetTestDexFileName("MainUncompressedAligned"), dex_location);

  // And try to load again.
  std::unique_ptr<OatFile> odex_file(OatFile::Open(/*zip_fd=*/-1,
                                                   oat_location,
                                                   oat_location,
                                                   /*executable=*/false,
                                                   /*low_4gb=*/false,
                                                   dex_location,
                                                   &error_msg));
  EXPECT_TRUE(odex_file == nullptr);
  EXPECT_NE(std::string::npos, error_msg.find("expected 2 uncompressed dex files, but found 1"))
      << error_msg;
}

TEST_F(OatFileTest, DlOpenLoad) {
  std::string dex_location = GetScratchDir() + "/LoadOat.jar";

  Copy(GetDexSrc1(), dex_location);
  GenerateOatForTest(dex_location.c_str(), CompilerFilter::kSpeed);

  std::string oat_location;
  std::string error_msg;
  ASSERT_TRUE(OatFileAssistant::DexLocationToOatFilename(
      dex_location, kRuntimeISA, &oat_location, &error_msg))
      << error_msg;

  // Clear previous errors if any.
  dlerror();
  error_msg.clear();
  std::unique_ptr<OatFile> odex_file(OatFile::Open(/*zip_fd=*/-1,
                                                   oat_location,
                                                   oat_location,
                                                   /*executable=*/true,
                                                   /*low_4gb=*/false,
                                                   dex_location,
                                                   &error_msg));
  ASSERT_NE(odex_file.get(), nullptr) << error_msg;

#ifdef __GLIBC__
  if (!error_msg.empty()) {
    // If a valid oat file was returned but there was an error message, then dlopen failed
    // but the backup ART ELF loader successfully loaded the oat file.
    // There are a few expected reasons for this:
    //   - a bug in glibc that prevents loading dynamic shared objects with a read-only dynamic
    //     section https://sourceware.org/bugzilla/show_bug.cgi?id=28340.
    //   - glibc >= 2.41 fails to dlopen shared objects that don't have GNU_STACK segment,
    //     see https://lists.gnu.org/archive/html/info-gnu/2025-01/msg00014.html
    ASSERT_TRUE(
        error_msg == "DlOpen does not support read-only .dynamic section." ||
        error_msg ==
            "Failed to dlopen '" + oat_location + "': " + oat_location +
                ": cannot enable executable stack as shared object requires: Invalid argument")
        << error_msg;
    GTEST_SKIP() << error_msg;
  }
#else
  // If a valid oat file was returned with no error message, then dlopen was successful.
  ASSERT_TRUE(error_msg.empty()) << error_msg;
#endif

  const char *dlerror_msg = dlerror();
  ASSERT_EQ(dlerror_msg, nullptr) << dlerror_msg;

  // Ensure that the oat file is loaded with dlopen by requesting information about it
  // using dladdr.
  Dl_info info;
  ASSERT_NE(dladdr(odex_file->Begin(), &info), 0);
  EXPECT_STREQ(info.dli_fname, oat_location.c_str())
      << "dli_fname: " << info.dli_fname
      << ", location: " << oat_location;
  EXPECT_STREQ(info.dli_sname, "oatdata") << info.dli_sname;
}

TEST_F(OatFileTest, RejectsCdex) {
  std::string dex_location = GetScratchDir() + "/LoadOat.jar";
  std::string odex_location = GetScratchDir() + "/LoadOat.odex";
  std::string vdex_location = GetVdexFilename(odex_location);

  Copy(GetDexSrc1(), dex_location);
  ASSERT_NO_FATAL_FAILURE(GenerateOdexForTest(dex_location, odex_location, CompilerFilter::kSpeed));

  // Patch the generated vdex file to simulate that it contains cdex.
  {
    size_t dex_offset;
    ASSERT_NO_FATAL_FAILURE(GetFirstDexFileOffset(vdex_location, &dex_offset));
    std::unique_ptr<File> vdex_file(OS::OpenFileReadWrite(vdex_location.c_str()));
    ASSERT_NE(vdex_file, nullptr) << strerror(errno);
    auto cleanup = android::base::make_scope_guard([&] { (void)vdex_file->FlushClose(); });
    constexpr std::string_view kCdexMagic = "cdex001\0"sv;
    ASSERT_LE(dex_offset + kCdexMagic.size(), vdex_file->GetLength()) << "Dex file too short";
    bool success = vdex_file->PwriteFully(kCdexMagic.data(), kCdexMagic.size(), dex_offset);
    ASSERT_TRUE(success) << strerror(errno);
    cleanup.Disable();
    ASSERT_EQ(vdex_file->FlushClose(), 0);
  }

  // Create `OatFile` from the vdex file together with the oat file. This should fail.
  {
    std::string error_msg;
    std::unique_ptr<OatFile> odex_file(OatFile::Open(/*zip_fd=*/-1,
                                                     odex_location,
                                                     odex_location,
                                                     /*executable=*/false,
                                                     /*low_4gb=*/false,
                                                     dex_location,
                                                     &error_msg));
    EXPECT_EQ(odex_file, nullptr) << "Cdex accepted unexpectedly";
    EXPECT_THAT(error_msg, HasSubstr("invalid dex file magic"));
  }

  // Create `OatFile` from the vdex file alone. This should fail too.
  {
    std::string error_msg;
    std::unique_ptr<VdexFile> vdex_file =
        VdexFile::Open(vdex_location, /*low_4gb=*/false, &error_msg);
    ASSERT_NE(vdex_file, nullptr);
    std::unique_ptr<OatFile> odex_file(OatFile::OpenFromVdex(/*zip_fd=*/-1,
                                                             std::move(vdex_file),
                                                             vdex_location,
                                                             /*context=*/nullptr,
                                                             kReasonVdex,
                                                             &error_msg));
    EXPECT_EQ(odex_file, nullptr) << "Cdex accepted unexpectedly";
    EXPECT_THAT(error_msg, HasSubstr("found dex file with invalid dex file version"));
  }
}

TEST_F(OatFileTest, GetMadviseRegionsNoProfile) {
  std::unique_ptr<OatFile> odex_file =
      CompileAndOpenOat(GetDexSrc1(), "GetMadviseRegionsNoProfile", CompilerFilter::kSpeed);
  ASSERT_NE(odex_file, nullptr);

  CheckMadviseRegions(*odex_file, /*only_startup=*/false, odex_file->Size());
  CheckMadviseRegions(*odex_file, /*only_startup=*/true, odex_file->Size());
}

TEST_F(OatFileTest, GetMadviseRegionsNonAot) {
  std::unique_ptr<OatFile> odex_file =
      CompileAndOpenOat(GetDexSrc1(), "GetMadviseRegionsNonAot", CompilerFilter::kVerify);
  ASSERT_NE(odex_file, nullptr);

  CheckMadviseRegions(*odex_file, /*only_startup=*/false, odex_file->Size());
  CheckMadviseRegions(*odex_file, /*only_startup=*/true, odex_file->Size());
}

TEST_F(OatFileTest, GetMadviseRegionsWithFullProfile) {
  std::string dex_location = GetScratchDir() + "/GetMadviseRegionsWithFullProfile.jar";
  Copy(GetDexSrc1(), dex_location);

  ScratchFile profile_file;
  std::vector<std::string> dex_files = {dex_location};
  GenerateProfile(ArrayRef<const std::string>(dex_files),
                  profile_file.GetFile(),
                  /*method_frequency=*/1,
                  /*type_frequency=*/1,
                  /*for_boot_image=*/false);

  std::unique_ptr<OatFile> odex_file = CompileAndOpenOat(
      dex_location,
      "GetMadviseRegionsWithFullProfile",
      CompilerFilter::kSpeedProfile,
      {"--profile-file=" + profile_file.GetFilename()});
  ASSERT_NE(odex_file, nullptr);

  CheckMadviseRegions(*odex_file, /*only_startup=*/false, odex_file->Size());
  const size_t expected_size = std::min(
      odex_file->Size(),
      static_cast<size_t>(odex_file->GetOatHeader().GetExecutableOffset()) +
          odex_file->GetOatHeader().GetExecutableStartupCodeSize());
  CheckMadviseRegions(*odex_file, /*only_startup=*/true, expected_size);
}

TEST_F(OatFileTest, GetMadviseRegionsMixedStartupMethods) {
  size_t method_idx_counter = 0;

  std::unique_ptr<OatFile> odex_file = CompileAndOpenOatWithProfile(
      GetTestDexFileName("Statics"),
      "GetMadviseRegionsMixedStartupMethods",
      [&]() {
        return (method_idx_counter++ % 2 == 0)
            ? (ProfileCompilationInfo::MethodHotness::kFlagStartup |
               ProfileCompilationInfo::MethodHotness::kFlagHot)
            : (ProfileCompilationInfo::MethodHotness::kFlagPostStartup |
               ProfileCompilationInfo::MethodHotness::kFlagHot);
      });
  ASSERT_NE(odex_file, nullptr);

  const OatHeader& header = odex_file->GetOatHeader();
  uint32_t exec_offset = header.GetExecutableOffset();
  uint32_t startup_code_size = header.GetExecutableStartupCodeSize();
  EXPECT_GT(startup_code_size, 0u);
  EXPECT_LT(startup_code_size, odex_file->Size() - exec_offset);

  CheckMadviseRegions(*odex_file, /*only_startup=*/false, odex_file->Size());
  CheckMadviseRegions(*odex_file, /*only_startup=*/true, exec_offset + startup_code_size);
}

TEST_F(OatFileTest, GetMadviseRegionsNoStartupMethods) {
  std::unique_ptr<OatFile> odex_file = CompileAndOpenOatWithProfile(
      GetDexSrc1(),
      "GetMadviseRegionsNoStartupMethods",
      ProfileCompilationInfo::MethodHotness::kFlagPostStartup |
          ProfileCompilationInfo::MethodHotness::kFlagHot);
  ASSERT_NE(odex_file, nullptr);

  EXPECT_EQ(0u, odex_file->GetOatHeader().GetExecutableStartupCodeSize());
  CheckMadviseRegions(*odex_file, /*only_startup=*/false, odex_file->Size());
  CheckMadviseRegions(*odex_file, /*only_startup=*/true,
                      odex_file->GetOatHeader().GetExecutableOffset());
}

TEST_F(OatFileTest, GetMadviseRegionsAllStartupMethods) {
  std::unique_ptr<OatFile> odex_file = CompileAndOpenOatWithProfile(
      GetDexSrc1(),
      "GetMadviseRegionsAllStartupMethods",
      ProfileCompilationInfo::MethodHotness::kFlagStartup |
          ProfileCompilationInfo::MethodHotness::kFlagHot);
  ASSERT_NE(odex_file, nullptr);

  const OatHeader& header = odex_file->GetOatHeader();
  uint32_t exec_offset = header.GetExecutableOffset();
  uint32_t startup_code_size = header.GetExecutableStartupCodeSize();
  EXPECT_GT(startup_code_size, 0u);
  EXPECT_EQ(odex_file->Size() - exec_offset, startup_code_size);

  CheckMadviseRegions(*odex_file, /*only_startup=*/false, odex_file->Size());
  CheckMadviseRegions(*odex_file, /*only_startup=*/true, odex_file->Size());
}

TEST_F(OatFileTest, StartupMethodsOrderAndCodeSizeMultiDex) {
  std::unique_ptr<OatFile> odex_file = CompileAndOpenOatWithProfile(
      GetTestDexFileName("ProfileTestMultiDex"),
      "StartupMethodsOrderAndCodeSizeMultiDex",
      [](const MethodReference& ref) {
        return (ref.index % 2 == 0)
            ? (ProfileCompilationInfo::MethodHotness::kFlagStartup |
               ProfileCompilationInfo::MethodHotness::kFlagHot)
            : (ProfileCompilationInfo::MethodHotness::kFlagPostStartup |
               ProfileCompilationInfo::MethodHotness::kFlagHot);
      });
  ASSERT_NE(odex_file, nullptr);

  const OatHeader& header = odex_file->GetOatHeader();
  uint32_t exec_offset = header.GetExecutableOffset();
  uint32_t startup_code_size = header.GetExecutableStartupCodeSize();
  EXPECT_GT(startup_code_size, 0u);
  EXPECT_LT(startup_code_size, odex_file->Size() - exec_offset);
  uint32_t boundary = exec_offset + startup_code_size;

  std::set<uint32_t> startup_offsets;
  std::set<const OatDexFile*> startup_oat_dex_files;
  std::vector<uint32_t> non_startup_offsets;
  size_t class_count = 0;

  for (const OatDexFile* oat_dex_file : odex_file->GetOatDexFiles()) {
    std::string error_msg;
    std::unique_ptr<const DexFile> dex_file = oat_dex_file->OpenDexFile(&error_msg);
    ASSERT_NE(dex_file, nullptr) << error_msg;
    for (ClassAccessor accessor : dex_file->GetClasses()) {
      class_count++;
      const OatFile::OatClass oat_class = oat_dex_file->GetOatClass(accessor.GetClassDefIndex());
      if (oat_class.GetType() == OatClassType::kNoneCompiled) {
        continue;
      }
      uint32_t method_index = 0;
      for (const ClassAccessor::Method& method : accessor.GetMethods()) {
        const OatMethodOffsets* method_offsets = oat_class.GetOatMethodOffsets(method_index++);
        if (method_offsets == nullptr || method_offsets->code_offset_ == 0) {
          continue;
        }
        uint32_t offset = method_offsets->code_offset_;
        if (method.GetIndex() % 2 == 0) {
          startup_offsets.insert(offset);
          startup_oat_dex_files.insert(oat_dex_file);
          EXPECT_GE(offset, exec_offset);
          EXPECT_LT(offset, boundary);
        } else {
          non_startup_offsets.push_back(offset);
        }
      }
    }
  }

  EXPECT_GT(startup_oat_dex_files.size(), 1u);
  EXPECT_GT(class_count, 1u);
  ASSERT_FALSE(startup_offsets.empty());

  size_t unique_non_startup_count = 0;
  for (uint32_t offset : non_startup_offsets) {
    if (startup_offsets.count(offset) == 0) {
      unique_non_startup_count++;
      EXPECT_GE(offset, boundary);
    }
  }
  EXPECT_GT(unique_non_startup_count, 0u);
}

}  // namespace art
