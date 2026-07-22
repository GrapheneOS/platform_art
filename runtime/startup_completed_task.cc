/*
 * Copyright (C) 2023 The Android Open Source Project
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

#include "startup_completed_task.h"

#include <optional>

#include "base/systrace.h"
#include "class_linker.h"
#include "base/compiler_filter.h"
#include "gc/heap.h"
#include "gc/scoped_gc_critical_section.h"
#include "gc/space/image_space.h"
#include "gc/space/space-inl.h"
#include "handle_scope-inl.h"
#include "linear_alloc-inl.h"
#include "mirror/dex_cache.h"
#include "mirror/object-inl.h"
#include "obj_ptr.h"
#include "runtime_image.h"
#include "scoped_thread_state_change-inl.h"
#include "thread.h"
#include "thread_list.h"

namespace art HIDDEN {

void StartupCompletedTask::Run([[maybe_unused]] Thread* self) {
  Runtime* const runtime = Runtime::Current();
  if (runtime->NotifyStartupCompleted()) {
    // Maybe generate a runtime app image. If the runtime is debuggable, boot
    // classpath classes can be dynamically changed, so don't bother generating an
    // image.
    if (!runtime->IsJavaDebuggable()) {
      std::optional<std::string> primary_apk_path = runtime->GetAppInfo()->GetPrimaryApkPath();
      if (primary_apk_path.has_value()) {
        std::string compiler_filter;
        std::string compilation_reason;
        runtime->GetAppInfo()->GetPrimaryApkOptimizationStatus(&compiler_filter,
                                                               &compilation_reason);
        CompilerFilter::Filter filter;
        if (CompilerFilter::ParseCompilerFilter(compiler_filter.c_str(), &filter) &&
            !CompilerFilter::IsAotCompilationEnabled(filter) &&
            !runtime->GetHeap()->HasAppImageSpaceFor(*primary_apk_path)) {
          RuntimeImage::WriteImageToDiskAsync();
        }
      }
    }
  }

  // Delete the thread pool used for app image loading since startup is assumed to be completed.
  ScopedTrace trace2("Delete thread pool");
  Runtime::Current()->DeleteThreadPool();
}

}  // namespace art
