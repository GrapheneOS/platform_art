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

#ifndef ART_ARTD_FILE_UTILS_H_
#define ART_ARTD_FILE_UTILS_H_

#include <sys/types.h>

#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "aidl/com/android/server/art/FsPermission.h"
#include "android-base/logging.h"
#include "android-base/result.h"
#include "android-base/strings.h"
#include "android-base/unique_fd.h"
#include "base/os.h"

namespace art {
namespace artd {

// Constants for special FD values used during verification.
// -1 indicates a placeholder that an input file should be loaded from the path rather than an FD.
constexpr int kUseFilePathInsteadOfFd = -1;
// -2 indicates a missing output file (which can be ignored if all outputs for the flag are
// missing).
constexpr int kMissingOutputFd = -2;

class ArtdInjector;
// A class that creates a new file that will eventually be committed to the given path. The new file
// is created at a temporary location. It will not overwrite the file at the given path until
// `CommitOrAbandon` has been called and will be automatically cleaned up on object destruction
// unless `CommitOrAbandon` has been called.
// The new file is opened without O_CLOEXEC so that it can be passed to subprocesses.
class NewFile {
 public:
  // Creates a new file at the given path with the given permission.
  static android::base::Result<std::unique_ptr<NewFile>> Create(
      const std::string& path, const aidl::com::android::server::art::FsPermission& fs_permission);

  NewFile(const NewFile&) = delete;
  NewFile& operator=(const NewFile&) = delete;
  NewFile(NewFile&& other) noexcept
      : fd_(std::exchange(other.fd_, -1)),
        final_path_(std::move(other.final_path_)),
        temp_path_(std::move(other.temp_path_)),
        temp_id_(std::move(other.temp_id_)),
        fs_permission_(other.fs_permission_) {}

  // Deletes the file if it is not committed.
  virtual ~NewFile();

  int Fd() const { return fd_; }

  // The path that the file will eventually be committed to.
  const std::string& FinalPath() const { return final_path_; }

  // The path to the new file.
  const std::string& TempPath() const { return temp_path_; }

  // The unique ID of the new file. Can be used by `BuildTempPath` for reconstructing the path to
  // the file.
  const std::string& TempId() const { return temp_id_; }

  // Closes the new file, keeps it, moves the file to the final path, and overwrites any existing
  // file at that path, or abandons the file on failure. The fd will be invalid after this function
  // is called.
  android::base::Result<void> CommitOrAbandon();

  // Closes the new file and keeps it at the temporary location. The file will not be automatically
  // cleaned up on object destruction. The file can be found at `TempPath()` (i.e.,
  // `BuildTempPath(FinalPath(), TempId())`). The fd will be invalid after this function is called.
  virtual android::base::Result<void> Keep();

  // Unlinks and closes the new file if it is not committed. The fd will be invalid after this
  // function is called.
  void Cleanup();

  // Commits all new files, replacing old files, and removes given files in addition. Or abandons
  // new files and restores old files at best effort if any error occurs. The fds will be invalid
  // after this function is called.
  //
  // Note: This function is NOT thread-safe. It is intended to be used in single-threaded code or in
  // cases where some race condition is acceptable.
  //
  // Usage:
  //
  // Commit `file_1` and `file_2`, and remove the file at "path_3":
  //   CommitAllOrAbandon({file_1, file_2}, {"path_3"});
  static android::base::Result<void> CommitAllOrAbandon(
      const std::vector<NewFile*>& files_to_commit,
      const std::vector<std::string_view>& files_to_remove = {});

  // Returns the path to a temporary file. See `Keep`.
  static std::string BuildTempPath(std::string_view final_path, const std::string& id);

 private:
  NewFile(const std::string& path,
          const aidl::com::android::server::art::FsPermission& fs_permission)
      : final_path_(path), fs_permission_(fs_permission) {}

  android::base::Result<void> Init();

  // Unlinks the new file. The fd will still be valid after this function is called.
  void Unlink();

  int fd_ = -1;
  std::string final_path_;
  std::string temp_path_;
  std::string temp_id_;
  aidl::com::android::server::art::FsPermission fs_permission_;
};

class FdLogger {
 public:
  void Add(const NewFile& file) { fd_mapping_.emplace_back(file.Fd(), file.TempPath()); }
  void Add(const File& file) { fd_mapping_.emplace_back(file.Fd(), file.GetPath()); }

  std::string GetFds() {
    std::vector<int> fds;
    fds.reserve(fd_mapping_.size());
    for (const auto& [fd, path] : fd_mapping_) {
      fds.push_back(fd);
    }
    return ::android::base::Join(fds, ':');
  }

 private:
  std::vector<std::pair<int, std::string>> fd_mapping_;
  friend std::ostream& operator<<(std::ostream& os, const FdLogger& fd_logger);
};

std::ostream& operator<<(std::ostream& os, const FdLogger& fd_logger);

class FileHolderInterface {
 public:
  class FileInfo {
   public:
    explicit FileInfo(const File* file) : file_(file) {}
    explicit FileInfo(const NewFile* file) : file_(file) {}
    int Fd() const {
      if (std::holds_alternative<const File*>(file_)) {
        return std::get<const File*>(file_)->Fd();
      }
      return std::get<const NewFile*>(file_)->Fd();
    }
    std::string_view GetPath() const {
      if (std::holds_alternative<const File*>(file_)) {
        return std::get<const File*>(file_)->GetPath();
      }
      return std::get<const NewFile*>(file_)->TempPath();
    }

   private:
    std::variant<const File*, const NewFile*> file_;
  };
  virtual ~FileHolderInterface() = default;
  virtual android::base::Result<FileInfo> OpenTemporaryOutputFile(
      const std::string& path,
      const aidl::com::android::server::art::FsPermission& fs_permission) = 0;
  virtual android::base::Result<FileInfo> OpenOutputFileForCommit(
      const std::string& path,
      const aidl::com::android::server::art::FsPermission& fs_permission,
      bool maybe_enable_verity = false) = 0;

  virtual android::base::Result<FileInfo> OpenInputFile(const std::string& path) = 0;
  virtual void AddInputFiles(std::vector<std::unique_ptr<File>>&& files) = 0;
  virtual void MarkFileForDeletion(const std::string& path) = 0;
  virtual FdLogger* GetFdLogger() = 0;
};

class FileHolderForCompilation : public FileHolderInterface {
 public:
  explicit FileHolderForCompilation(ArtdInjector* injector, bool use_compos)
      : use_compos_(use_compos), injector_(injector) {
    if (!use_compos) {
      fd_logger_ = std::make_unique<FdLogger>();
    }
  }
  android::base::Result<FileInfo> OpenTemporaryOutputFile(
      const std::string& path,
      const aidl::com::android::server::art::FsPermission& fs_permission) override;
  android::base::Result<FileInfo> OpenOutputFileForCommit(
      const std::string& path,
      const aidl::com::android::server::art::FsPermission& fs_permission,
      bool maybe_enable_verity = false) override;
  android::base::Result<FileInfo> OpenInputFile(const std::string& path) override;
  void AddInputFiles(std::vector<std::unique_ptr<File>>&& files) override;

  void MarkFileForDeletion(const std::string& path) override;
  FdLogger* GetFdLogger() override;
  // Commits all new files and removes files marked for deletion. Or abandons new files and restores
  // old files at best effort if any error occurs.
  android::base::Result<void> CommitAllOrAbandon();
  // Returns the size of all files before commit in bytes.
  size_t GetSizeBytesBeforeCommit() const { return size_before_bytes_; }
  // Returns the size of all files after commit in bytes.
  size_t GetSizeBytesAfterCommit() const { return size_after_bytes_; }
  // Enables verity on all files that have been committed and are marked for verity enablement.
  android::base::Result<void> MaybeEnableVerityOnCommittedFiles();

 private:
  android::base::Result<FileInfo> OpenOutputFile(
      const std::string& path,
      const aidl::com::android::server::art::FsPermission& fs_permission,
      bool commit_file,
      bool enable_verity);
  bool use_compos_;
  ArtdInjector* injector_;
  std::vector<std::unique_ptr<File>> input_files_;
  std::vector<std::unique_ptr<NewFile>> output_files_no_commit_;
  std::vector<std::unique_ptr<NewFile>> files_to_commit_;
  std::vector<NewFile*> files_to_enable_verity_;
  std::vector<std::string> files_to_delete_;
  std::unique_ptr<FdLogger> fd_logger_{nullptr};

  size_t size_before_bytes_{0};
  size_t size_after_bytes_{0};
};

class FileHolderForVerification : public FileHolderInterface {
 public:
  FileHolderForVerification() = default;
  android::base::Result<FileInfo> OpenTemporaryOutputFile(
      const std::string& path,
      const aidl::com::android::server::art::FsPermission& fs_permission) override;
  android::base::Result<FileInfo> OpenOutputFileForCommit(
      const std::string& path,
      const aidl::com::android::server::art::FsPermission& fs_permission,
      bool maybe_enable_verity = false) override;
  android::base::Result<FileInfo> OpenInputFile(const std::string& path) override;
  void AddInputFiles(std::vector<std::unique_ptr<File>>&& files) override;
  void MarkFileForDeletion(const std::string& /*path*/) override {}
  FdLogger* GetFdLogger() override { return nullptr; }

 private:
  std::vector<std::unique_ptr<File>> files_;
};

// Opens a file for reading.
android::base::Result<std::unique_ptr<File>> OpenFileForReading(const std::string& path);

// Opens a directory as a dirfd.
android::base::Result<android::base::unique_fd> OpenDirectory(const std::string& path);

// Converts FsPermission to Linux access mode for a file.
mode_t FileFsPermissionToMode(const aidl::com::android::server::art::FsPermission& fs_permission);

// Converts FsPermission to Linux access mode for a directory.
mode_t DirFsPermissionToMode(const aidl::com::android::server::art::FsPermission& fs_permission);

// Changes the owner based on FsPermission.
android::base::Result<void> Chown(
    const std::string& path, const aidl::com::android::server::art::FsPermission& fs_permission);

// Moves every file in `files_to_move` from a given location to another, replacing the existing file
// at the destination if it exists, and removes files in `files_to_remove` in addition. Or abandons
// all files in `files_to_move` and restores old files at best effort if any error occurs.
//
// This function does not accept duplicate paths. Passing duplicate paths to this function leads to
// undefined behavior.
//
// Note: This function is NOT thread-safe. It is intended to be used in single-threaded code or in
// cases where some race condition is acceptable.
//
// Usage:
//
// Move file at `path_1` to `path_2`, move file at `path_3` to `file_4`, and remove the file at
// "path_5":
//   MoveAllOrAbandon({{"path_1", "path_2"}, {"path_3", "path_4}}, {"path_5"});
android::base::Result<void> MoveAllOrAbandon(
    const std::vector<std::pair<std::string_view, std::string_view>>& files_to_move,
    const std::vector<std::string_view>& files_to_remove = {});

// Same as above, but takes `std::string`s.
android::base::Result<void> MoveAllOrAbandon(
    const std::vector<std::pair<std::string, std::string>>& files_to_move,
    const std::vector<std::string>& files_to_remove = {});

// Returns the size of the file at the given path, or nullopt if the file does not exist or an error
// occurs.
std::optional<int64_t> GetSize(std::string_view path);
}  // namespace artd
}  // namespace art

#endif  // ART_ARTD_FILE_UTILS_H_
