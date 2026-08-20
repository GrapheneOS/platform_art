/*
 * Copyright (C) 2022 The Android Open Source Project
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

#include "file_utils.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <unistd.h>

#include <filesystem>
#include <memory>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_set>
#include <utility>

#include "aidl/com/android/server/art/FsPermission.h"
#include "android-base/errors.h"
#include "android-base/logging.h"
#include "android-base/result.h"
#include "android-base/scopeguard.h"
#include "android-base/unique_fd.h"
#include "artd.h"
#include "base/macros.h"
#include "base/os.h"
#include "base/stl_util.h"
#include "base/unix_file/fd_file.h"

#ifdef ART_TARGET_ANDROID
#include <linux/fsverity.h>
#endif

namespace art {
namespace artd {

namespace {

using ::aidl::com::android::server::art::FsPermission;
using ::android::base::Error;
using ::android::base::Join;
using ::android::base::make_scope_guard;
using ::android::base::Result;
using ::android::base::unique_fd;
using FileInfo = FileHolderInterface::FileInfo;

void UnlinkIfExists(std::string_view path) {
  std::error_code ec;
  std::filesystem::remove(path, ec);
  if (ec) {
    LOG(WARNING) << ART_FORMAT("Failed to remove file '{}': {}", path, ec.message());
  }
}
}  // namespace

std::optional<int64_t> GetSize(std::string_view path) {
  std::error_code ec;
  int64_t size = std::filesystem::file_size(path, ec);
  if (ec) {
    // It is okay if the file does not exist. We don't have to log it.
    if (ec.value() != ENOENT) {
      LOG(ERROR) << ART_FORMAT("Failed to get the file size of '{}': {}", path, ec.message());
    }
    return std::nullopt;
  }
  return size;
}

Result<std::unique_ptr<NewFile>> NewFile::Create(const std::string& path,
                                                 const FsPermission& fs_permission) {
  std::unique_ptr<NewFile> output_file(new NewFile(path, fs_permission));
  OR_RETURN(output_file->Init());
  return output_file;
}

NewFile::~NewFile() { Cleanup(); }

Result<void> NewFile::Keep() {
  if (close(std::exchange(fd_, -1)) != 0) {
    return ErrnoErrorf("Failed to close file '{}'", temp_path_);
  }
  return {};
}

Result<void> NewFile::CommitOrAbandon() {
  auto cleanup = make_scope_guard([this] { Unlink(); });
  OR_RETURN(Keep());
  std::error_code ec;
  std::filesystem::rename(temp_path_, final_path_, ec);
  if (ec) {
    // If this fails because the temp file doesn't exist, it could be that the file is deleted by
    // `Artd::cleanup` if that method is run simultaneously. At the time of writing, this should
    // never happen because `Artd::cleanup` is only called at the end of the backgrond dexopt job.
    return Errorf(
        "Failed to move new file '{}' to path '{}': {}", temp_path_, final_path_, ec.message());
  }
  cleanup.Disable();
  return {};
}

void NewFile::Cleanup() {
  if (fd_ >= 0) {
    Unlink();
    if (close(std::exchange(fd_, -1)) != 0) {
      // Nothing we can do. If the file is already unlinked, it will go away when the process exits.
      PLOG(WARNING) << "Failed to close file '" << temp_path_ << "'";
    }
  }
}

Result<void> NewFile::Init() {
  mode_t mode = FileFsPermissionToMode(fs_permission_);
  // "<path_>.XXXXXX.tmp".
  temp_path_ = BuildTempPath(final_path_, "XXXXXX");
  fd_ = mkstemps(temp_path_.data(), /*suffixlen=*/4);
  if (fd_ < 0) {
    return ErrnoErrorf("Failed to create temp file for '{}'", final_path_);
  }
  temp_id_ = temp_path_.substr(/*pos=*/final_path_.length() + 1, /*count=*/6);
  if (fchmod(fd_, mode) != 0) {
    return ErrnoErrorf("Failed to chmod file '{}'", temp_path_);
  }
  OR_RETURN(Chown(temp_path_, fs_permission_));
  return {};
}

void NewFile::Unlink() {
  // This should never fail. We were able to create the file, so we should be able to remove it.
  UnlinkIfExists(temp_path_);
}

Result<void> NewFile::CommitAllOrAbandon(const std::vector<NewFile*>& files_to_commit,
                                         const std::vector<std::string_view>& files_to_remove) {
  std::vector<std::pair<std::string_view, std::string_view>> files_to_move;

  auto cleanup = make_scope_guard([&]() {
    for (NewFile* file : files_to_commit) {
      file->Unlink();
    }
  });
  for (NewFile* file : files_to_commit) {
    OR_RETURN(file->Keep());
    files_to_move.emplace_back(file->TempPath(), file->FinalPath());
  }
  cleanup.Disable();

  return MoveAllOrAbandon(files_to_move, files_to_remove);
}

Result<void> MoveAllOrAbandon(
    const std::vector<std::pair<std::string_view, std::string_view>>& files_to_move,
    const std::vector<std::string_view>& files_to_remove) {
  std::vector<std::pair<std::string_view, std::string>> moved_files;
  std::unordered_set<std::string_view> committed_files;

  auto cleanup = make_scope_guard([&]() {
    // Clean up `files_to_move`.
    for (const auto& [src_path, dst_path] : files_to_move) {
      if (committed_files.find(dst_path) != committed_files.end()) {
        UnlinkIfExists(dst_path);
      } else {
        UnlinkIfExists(src_path);
      }
    }

    // Move old files back.
    for (const auto& [original_path, temp_path] : moved_files) {
      std::error_code ec;
      std::filesystem::rename(temp_path, original_path, ec);
      if (ec) {
        // This should never happen. We were able to move the file from `original_path` to
        // `temp_path`. We should be able to move it back.
        LOG(WARNING) << ART_FORMAT("Failed to move old file '{}' back from temporary path '{}': {}",
                                   original_path,
                                   temp_path,
                                   ec.message());
      }
    }
  });

  // Move old files to temporary locations.
  std::vector<std::string_view> all_files_to_remove;
  all_files_to_remove.reserve(files_to_move.size() + files_to_remove.size());
  for (const auto& [src_path, dst_path] : files_to_move) {
    all_files_to_remove.push_back(dst_path);
  }
  all_files_to_remove.insert(
      all_files_to_remove.end(), files_to_remove.begin(), files_to_remove.end());

  for (std::string_view original_path : all_files_to_remove) {
    std::error_code ec;
    std::filesystem::file_status status = std::filesystem::status(original_path, ec);
    if (!std::filesystem::status_known(status)) {
      return Errorf("Failed to get status of old file '{}': {}", original_path, ec.message());
    }
    if (std::filesystem::is_directory(status)) {
      return ErrnoErrorf("Old file '{}' is a directory", original_path);
    }
    if (std::filesystem::exists(status)) {
      std::string temp_path = NewFile::BuildTempPath(original_path, "XXXXXX");
      int fd = mkstemps(temp_path.data(), /*suffixlen=*/4);
      if (fd < 0) {
        return ErrnoErrorf("Failed to create temporary path for old file '{}'", original_path);
      }
      close(fd);

      std::filesystem::rename(original_path, temp_path, ec);
      if (ec) {
        UnlinkIfExists(temp_path);
        return Errorf("Failed to move old file '{}' to temporary path '{}': {}",
                      original_path,
                      temp_path,
                      ec.message());
      }

      moved_files.push_back({original_path, std::move(temp_path)});
    }
  }

  // Move `files_to_move`.
  for (const auto& [src_path, dst_path] : files_to_move) {
    std::error_code ec;
    std::filesystem::rename(src_path, dst_path, ec);
    if (ec) {
      return Errorf("Failed to move file from '{}' to '{}': {}", src_path, dst_path, ec.message());
    }
    committed_files.insert(dst_path);
  }

  cleanup.Disable();

  // Clean up old files.
  for (const auto& [original_path, temp_path] : moved_files) {
    // This should never fail.  We were able to move the file to `temp_path`. We should be able to
    // remove it.
    UnlinkIfExists(temp_path);
  }

  return {};
}

android::base::Result<void> MoveAllOrAbandon(
    const std::vector<std::pair<std::string, std::string>>& files_to_move,
    const std::vector<std::string>& files_to_remove) {
  std::vector<std::pair<std::string_view, std::string_view>> files_to_move_view;
  files_to_move_view.reserve(files_to_move.size());
  for (const auto& [src, dst] : files_to_move) {
    files_to_move_view.emplace_back(src, dst);
  }

  std::vector<std::string_view> files_to_remove_view;
  files_to_remove_view.reserve(files_to_remove.size());
  for (const std::string& file : files_to_remove) {
    files_to_remove_view.emplace_back(file);
  }
  return MoveAllOrAbandon(files_to_move_view, files_to_remove_view);
}

std::string NewFile::BuildTempPath(std::string_view final_path, const std::string& id) {
  return ART_FORMAT("{}.{}.tmp", final_path, id);
}

Result<std::unique_ptr<File>> OpenFileForReading(const std::string& path) {
  std::unique_ptr<File> file(OS::OpenFileForReading(path.c_str()));
  if (file == nullptr) {
    return ErrnoErrorf("Failed to open file '{}'", path);
  }
  return file;
}

Result<unique_fd> OpenDirectory(const std::string& path) {
  unique_fd dirfd(open(path.c_str(), O_RDONLY | O_DIRECTORY));
  if (dirfd < 0) {
    return ErrnoErrorf("Failed to open dir '{}'", path);
  }
  return dirfd;
}

mode_t FileFsPermissionToMode(const FsPermission& fs_permission) {
  return S_IRUSR | S_IWUSR | S_IRGRP | (fs_permission.isOtherReadable ? S_IROTH : 0) |
         (fs_permission.isOtherExecutable ? S_IXOTH : 0);
}

mode_t DirFsPermissionToMode(const FsPermission& fs_permission) {
  return FileFsPermissionToMode(fs_permission) | S_IXUSR | S_IXGRP;
}

Result<void> Chown(const std::string& path, const FsPermission& fs_permission) {
  if (fs_permission.uid < 0 && fs_permission.gid < 0) {
    // Keep the default owner.
  } else if (fs_permission.uid < 0 || fs_permission.gid < 0) {
    return Errorf("uid and gid must be both non-negative or both negative, got {} and {}.",
                  fs_permission.uid,
                  fs_permission.gid);
  }
  if (chown(path.c_str(), fs_permission.uid, fs_permission.gid) != 0) {
    return ErrnoErrorf("Failed to chown '{}'", path);
  }
  return {};
}

std::ostream& operator<<(std::ostream& os, const FdLogger& fd_logger) {
  for (const auto& [fd, path] : fd_logger.fd_mapping_) {
    os << fd << ":" << path << ' ';
  }
  return os;
}

Result<FileInfo> FileHolderForCompilation::OpenOutputFile(const std::string& path,
                                                          const FsPermission& fs_permission,
                                                          bool add_file_to_commit_list,
                                                          bool maybe_enable_verity) {
  std::unique_ptr<NewFile> new_file = OR_RETURN(NewFile::Create(path, fs_permission));
  FileInfo file_info(new_file.get());
  if (fd_logger_ != nullptr) {
    fd_logger_->Add(*new_file);
  }
  if (add_file_to_commit_list) {
    if (maybe_enable_verity && use_compos_) {
      files_to_enable_verity_.push_back(new_file.get());
    }
    files_to_commit_.push_back(std::move(new_file));
  } else {
    output_files_no_commit_.push_back(std::move(new_file));
  }
  return file_info;
}

Result<FileInfo> FileHolderForCompilation::OpenTemporaryOutputFile(
    const std::string& path, const FsPermission& fs_permission) {
  return OpenOutputFile(
      path, fs_permission, /*add_file_to_commit_list=*/false, /*enable_verity=*/false);
}

Result<FileInfo> FileHolderForCompilation::OpenOutputFileForCommit(
    const std::string& path, const FsPermission& fs_permission, bool maybe_enable_verity) {
  return OpenOutputFile(
      path, fs_permission, /*add_file_to_commit_list=*/true, /*enable_verity=*/maybe_enable_verity);
}

Result<FileInfo> FileHolderForCompilation::OpenInputFile(const std::string& path) {
  std::unique_ptr<File> file = OR_RETURN(OpenFileForReading(path));
  if (fd_logger_ != nullptr) {
    fd_logger_->Add(*file);
  }
  FileInfo file_info(file.get());
  input_files_.push_back(std::move(file));
  return file_info;
}

void FileHolderForCompilation::AddInputFiles(std::vector<std::unique_ptr<File>>&& files) {
  for (auto& file : files) {
    if (fd_logger_ != nullptr) {
      fd_logger_->Add(*file);
    }
    input_files_.push_back(std::move(file));
  }
}

void FileHolderForCompilation::MarkFileForDeletion(const std::string& path) {
  files_to_delete_.push_back(path);
}

FdLogger* FileHolderForCompilation::GetFdLogger() { return fd_logger_.get(); }

Result<void> FileHolderForCompilation::CommitAllOrAbandon() {
  std::vector<NewFile*> files_to_commit = MakeNonOwningPointerVector(files_to_commit_);
  std::vector<std::string_view> files_to_delete;
  files_to_delete.reserve(files_to_delete_.size());  // Optimization: prevent multiple reallocations
  std::ranges::transform(files_to_delete_,
                         std::back_inserter(files_to_delete),
                         [](const std::string& s) { return std::string_view(s); });

  for (NewFile* file : files_to_commit) {
    size_after_bytes_ += GetSize(file->TempPath()).value_or(0);
    size_before_bytes_ += GetSize(file->FinalPath()).value_or(0);
  }
  for (std::string_view file : files_to_delete) {
    size_before_bytes_ += GetSize(file).value_or(0);
  }
  return NewFile::CommitAllOrAbandon(files_to_commit, files_to_delete);
}

Result<void> FileHolderForCompilation::MaybeEnableVerityOnCommittedFiles() {
  std::vector<std::string> errors;
  for (NewFile* file : files_to_enable_verity_) {
    const std::string& path = file->FinalPath();

    if (file->Fd() >= 0) {
      errors.push_back(ART_FORMAT("A rw fd for '{}' is still open", path));
      continue;
    }

    Result<std::unique_ptr<File>> read_only_file = OpenFileForReading(path);
    if (!read_only_file.has_value()) {
      errors.push_back(ART_FORMAT(
          "Failed to open file '{}' for verity: {}", path, read_only_file.error().message()));
      continue;
    }

    if (Result<void> result = injector_->EnableFsVerity(**read_only_file); !result.has_value()) {
      errors.push_back(result.error().message());
    }
  }
  files_to_enable_verity_.clear();
  if (!errors.empty()) {
    return Errorf("{}", Join(errors, "; "));
  }
  return {};
}

Result<FileInfo> FileHolderForVerification::OpenTemporaryOutputFile(
    const std::string& path, [[maybe_unused]] const FsPermission& fs_permission) {
  auto dummy = std::make_unique<File>(kMissingOutputFd, path, /*check_usage=*/false);
  FileInfo file_info(dummy.get());
  files_.push_back(std::move(dummy));
  return file_info;
}

Result<FileInfo> FileHolderForVerification::OpenOutputFileForCommit(
    const std::string& path, const FsPermission& /*fs_permission*/, bool /*maybe_enable_verity*/) {
  Result<std::unique_ptr<File>> file = OpenFileForReading(path);
  if (file.ok()) {
    FileInfo file_info(file->get());
    files_.push_back(std::move(file.value()));
    return file_info;
  }

  // We may fail to open the file if it does not exist (e.g., optional artifacts like
  // swap files or .art images that were not generated by the compilation).
  // For verification, we create and return a dummy file with an invalid FD (kMissingOutputFd, i.e.
  // -2) instead of failing the entire process immediately. The `VerificationCmdlineBuilder` will
  // either ignore this argument entirely (if it's in `kIgnoredArgs`, like `--swap-fd`), or it will
  // try to match the FD against the manifest and fail the verification later if the artifact was
  // actually required by the manifest.
  LOG(DEBUG) << "Failed to open output file for verification (returning dummy -2 FD): "
             << file.error().message();

  auto dummy = std::make_unique<File>(kMissingOutputFd, path, /*check_usage=*/false);
  FileInfo file_info(dummy.get());
  files_.push_back(std::move(dummy));
  return file_info;
}

Result<FileInfo> FileHolderForVerification::OpenInputFile(const std::string& path) {
  std::unique_ptr<File> file = OR_RETURN(OpenFileForReading(path));
  FileInfo file_info(file.get());
  files_.push_back(std::move(file));
  return file_info;
}

void FileHolderForVerification::AddInputFiles(std::vector<std::unique_ptr<File>>&& files) {
  std::move(files.begin(), files.end(), std::back_inserter(files_));
}

}  // namespace artd
}  // namespace art
