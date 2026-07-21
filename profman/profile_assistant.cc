/*
 * Copyright (C) 2016 The Android Open Source Project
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

#include "profile_assistant.h"

#include "base/os.h"
#include "base/unix_file/fd_file.h"
#include "profman/profman_result.h"

namespace art {

// Minimum number of new methods/classes that profiles
// must contain to enable recompilation.
static constexpr const uint32_t kMinNewMethodsForCompilation = 100;
static constexpr const uint32_t kMinNewClassesForCompilation = 50;

ProfmanResult::ProcessingResult ProfileAssistant::ProcessProfilesInternal(
    const std::vector<std::unique_ptr<File>>& profile_files,
    const std::unique_ptr<File>& reference_profile_file,
    const ProfileCompilationInfo::ProfileLoadFilterFn& filter_fn,
    const Options& options) {
  ProfileCompilationInfo info(options.IsBootImageMerge());

  // Load the reference profile.
  if (!info.Load(reference_profile_file->Fd(), /*merge_classes=*/ true, filter_fn)) {
    LOG(WARNING) << "Could not load reference profile file";
    return ProfmanResult::kErrorBadProfiles;
  }

  if (options.IsBootImageMerge() && !info.IsForBootImage()) {
    LOG(WARNING) << "Requested merge for boot image profile but the reference profile is regular.";
    return ProfmanResult::kErrorBadProfiles;
  }

  // Store the current state of the reference profile before merging with the current profiles.
  const bool is_low_ram = options.IsLowRam();
  uint32_t number_of_methods = info.GetNumberOfMethodsForCompilation(is_low_ram);
  uint32_t number_of_classes = info.GetNumberOfResolvedClasses();

  // Merge all current profiles.
  for (size_t i = 0; i < profile_files.size(); i++) {
    ProfileCompilationInfo cur_info(options.IsBootImageMerge());
    if (!cur_info.Load(profile_files[i]->Fd(), /*merge_classes=*/ true, filter_fn)) {
      LOG(WARNING) << "Could not load profile file at index " << i;
      if (options.IsForceMerge() || options.IsForceMergeAndAnalyze()) {
        // If we have to merge forcefully, ignore load failures.
        // This is useful for boot image profiles to ignore stale profiles which are
        // cleared lazily.
        continue;
      }
      // TODO: Do we really need to use a different error code for version mismatch?
      ProfileCompilationInfo wrong_info(!options.IsBootImageMerge());
      if (wrong_info.Load(profile_files[i]->Fd(), /*merge_classes=*/ true, filter_fn)) {
        return ProfmanResult::kErrorDifferentVersions;
      }
      return ProfmanResult::kErrorBadProfiles;
    }

    if (!info.MergeWith(cur_info)) {
      LOG(WARNING) << "Could not merge profile file at index " << i;
      return ProfmanResult::kErrorBadProfiles;
    }
  }

  // If we perform a forced merge do not analyze the difference between profiles.
  if (!options.IsForceMerge()) {
    if (info.IsEmpty()) {
      return ProfmanResult::kSkipCompilationEmptyProfiles;
    }

    uint32_t merged_number_of_methods = info.GetNumberOfMethodsForCompilation(is_low_ram);
    if (options.IsForceMergeAndAnalyze()) {
      // When we force merge and analyze, we want to always recompile unless there is absolutely no
      // difference between before and after the merge (i.e., the classes and methods in the
      // reference profile were already a superset of those in all current profiles before the
      // merge.)
      if (merged_number_of_methods == number_of_methods &&
          info.GetNumberOfResolvedClasses() == number_of_classes) {
        return ProfmanResult::kSkipCompilationSmallDelta;
      }
    } else {
      uint32_t min_change_in_methods_for_compilation = std::max(
          (options.GetMinNewMethodsPercentChangeForCompilation() * number_of_methods) / 100,
          kMinNewMethodsForCompilation);
      uint32_t min_change_in_classes_for_compilation = std::max(
          (options.GetMinNewClassesPercentChangeForCompilation() * number_of_classes) / 100,
          kMinNewClassesForCompilation);
      // Check if there is enough new information added by the current profiles.
      if (((merged_number_of_methods - number_of_methods) <
           min_change_in_methods_for_compilation) &&
          ((info.GetNumberOfResolvedClasses() - number_of_classes) <
           min_change_in_classes_for_compilation)) {
        return ProfmanResult::kSkipCompilationSmallDelta;
      }
    }
  }

  // We were successful in merging all profile information. Update the reference profile.
  if (!reference_profile_file->ClearContent()) {
    PLOG(WARNING) << "Could not clear reference profile file";
    return ProfmanResult::kErrorIO;
  }
  if (!info.Save(reference_profile_file->Fd())) {
    LOG(WARNING) << "Could not save reference profile file";
    return ProfmanResult::kErrorIO;
  }

  return options.IsForceMerge() ? ProfmanResult::kSuccess : ProfmanResult::kCompile;
}

ProfmanResult::ProcessingResult ProfileAssistant::ProcessProfiles(
    const std::vector<std::string>& profile_filenames,
    const std::vector<int>& profile_fds,
    const std::string& reference_profile_filename,
    int reference_profile_fd,
    const ProfileCompilationInfo::ProfileLoadFilterFn& filter_fn,
    const Options& options) {
  std::string error;
  std::vector<std::unique_ptr<File>> profile_files;
  std::unique_ptr<File> reference_profile_file;
  std::vector<ScopedFlock> flocks;

  if (!reference_profile_filename.empty()) {
    for (const std::string& filename : profile_filenames) {
      std::unique_ptr<File> file(OS::OpenFileForReading(filename.c_str()));
      if (file == nullptr) {
        PLOG(WARNING) << "Could not open profile file: " << filename;
        return ProfmanResult::kErrorCannotLock;
      }
      profile_files.push_back(std::move(file));
    }

    reference_profile_file.reset(OS::OpenFileReadWrite(reference_profile_filename.c_str()));
    if (reference_profile_file == nullptr) {
      PLOG(WARNING) << "Could not open reference profile file: " << reference_profile_filename;
      return ProfmanResult::kErrorCannotLock;
    }
    reference_profile_file->MarkUnchecked();
  } else {
    for (int fd : profile_fds) {
      profile_files.push_back(
          std::make_unique<File>(fd, "profile", /*check_usage=*/false, /*read_only_mode=*/true));
    }
    reference_profile_file = std::make_unique<File>(
        reference_profile_fd, "reference-profile", /*check_usage=*/false, /*read_only_mode=*/false);
  }

  if (!ProfileCompilationInfo::HasArtService()) {
    for (const std::unique_ptr<File>& file : profile_files) {
      ScopedFlock flock = LockedFile::DupOf(
          file->Fd(), file->GetPath(), /*read_only_mode=*/true, /*block=*/true, &error);
      if (flock == nullptr) {
        LOG(WARNING) << error;
        return ProfmanResult::kErrorCannotLock;
      }
      flocks.push_back(std::move(flock));
    }
    ScopedFlock flock = LockedFile::DupOf(reference_profile_file->Fd(),
                                          reference_profile_file->GetPath(),
                                          /*read_only_mode=*/false,
                                          /*block=*/true,
                                          &error);
    if (flock == nullptr) {
      LOG(WARNING) << error;
      return ProfmanResult::kErrorCannotLock;
    }
    flocks.push_back(std::move(flock));
  }

  return ProcessProfilesInternal(profile_files, reference_profile_file, filter_fn, options);
}

}  // namespace art
