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

#include "dex2oat_sigbus_handler.h"

#include "common_runtime_test.h"
#include "base/mem_map.h"
#include "fault_handler.h"

namespace art HIDDEN {

class Dex2oatSigbusHandlerTest : public CommonRuntimeTest {
 protected:
  static constexpr int kReturnCode = 42;  // Use non-standard exit code.
  static constexpr int kUnreachableReturnCode = 73;

  void SetUp() override {
    CommonRuntimeTest::SetUp();
    fault_manager.Shutdown();
    fault_manager.Init(/*use_sig_chain=*/ false);
    fault_manager.AddHandler(new Dex2oatSigbusHandler(kReturnCode),
                             Dex2oatSigbusHandler::IsGeneratedCodeHandler());
  }

  template <class ParentCheck, class ChildFunc>
  void ForkAndTest(ParentCheck&& parent_check, ChildFunc&& child_func) {
    int pipefds[2];
    ASSERT_EQ(pipe(pipefds), 0);

    pid_t child = fork();
    if (child != 0) {
      // Parent process.
      ASSERT_GT(child, 0);  // Negative values mean failure to fork.
      close(pipefds[1]);

      // Read the output. We shall print it for unexpected exit status.
      char buffer[256];
      std::string output;
      ssize_t bytes;
      while ((bytes = read(pipefds[0], buffer, sizeof(buffer))) > 0) {
        output.append(buffer, bytes);
      }
      close(pipefds[0]);

      parent_check(child, output);
    } else {
      // Child process.
      close(pipefds[0]);

      // Redirect stdout and stderr and close the `pipefds[1]`.
      dup2(pipefds[1], STDOUT_FILENO);
      dup2(pipefds[1], STDERR_FILENO);
      close(pipefds[1]);

      child_func();

      // Should be unreachable.
      _exit(kUnreachableReturnCode);
    }
  }

  static void CheckSigbusExit(pid_t child, const std::string& output) {
    int status = 0;
    ASSERT_EQ(child, waitpid(child, &status, 0));
    ASSERT_TRUE(WIFEXITED(status)) << output;
    EXPECT_EQ(WEXITSTATUS(status), kReturnCode) << "Output:\n" << output;
  }

  static MemMap MapFile(const ScratchFile& file, size_t size) {
    std::string error_msg;
    MemMap memmap = MemMap::MapFile(size,
                                    PROT_READ | PROT_WRITE,
                                    MAP_SHARED,
                                    file.GetFd(),
                                    /*start=*/ 0,
                                    /*low_4gb=*/ false,
                                    file.GetFilename().c_str(),
                                    &error_msg);
    CHECK(memmap.IsValid()) << error_msg;
    return memmap;
  }
};

TEST_F(Dex2oatSigbusHandlerTest, ShortFile) {
  ForkAndTest(
      CheckSigbusExit,
      []() {
        // Create a temp file with at least one page.
        ScratchFile file;
        CHECK_EQ(0, file.GetFile()->SetLength(kMaxPageSize));
        // Unlink the file, so that it's removed when this process exits.
        // Otherwise the parent process can fail to remove the test's temporary directory.
        CHECK_EQ(unlink(file.GetFilename().c_str()), 0);
        // Map twice the size of the file into memory.
        MemMap memmap = MapFile(file, 2 * kMaxPageSize);
        // Register the mapped region with the SIGBUS handler.
        Dex2oatSigbusHandler::RegisterRegion(
            memmap.Begin(), memmap.Size(), file.GetFd(), /*offset=*/ 0u, file.GetFilename());
        // Should get SIGBUG and exit in the second half of the mapping.
        memset(memmap.Begin(), 0xaa, 2 * kMaxPageSize);
      });
}

// Same as the `ShortFile` test but passing bad FD to `Dex2oatSigbusHandler::RegisterRegion()`.
// Failure to fetch the file size must not prevent orderly exit.
TEST_F(Dex2oatSigbusHandlerTest, ShortFileBadFd) {
  static constexpr int kBadFd = -1;
  ForkAndTest(
      CheckSigbusExit,
      []() {
        // Create a temp file with at least one page.
        ScratchFile file;
        CHECK_EQ(0, file.GetFile()->SetLength(kMaxPageSize));
        // Unlink the file, so that it's removed when this process exits.
        // Otherwise the parent process can fail to remove the test's temporary directory.
        CHECK_EQ(unlink(file.GetFilename().c_str()), 0);
        // Map twice the size of the file into memory.
        MemMap memmap = MapFile(file, 2 * kMaxPageSize);
        // Register the mapped region with the SIGBUS handler.
        Dex2oatSigbusHandler::RegisterRegion(
            memmap.Begin(), memmap.Size(), kBadFd, /*offset=*/ 0u, file.GetFilename());
        // Should get SIGBUG and exit in the second half of the mapping.
        memset(memmap.Begin(), 0xaa, 2 * kMaxPageSize);
      });
}

}   // namespace art
