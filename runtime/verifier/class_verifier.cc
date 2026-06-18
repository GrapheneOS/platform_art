/*
 * Copyright (C) 2011 The Android Open Source Project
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

#include "class_verifier.h"

#include <android-base/logging.h>
#include <android-base/stringprintf.h>

#include "android-base/macros.h"
#include "art_method-inl.h"
#include "base/locks.h"
#include "base/logging.h"
#include "base/pointer_size.h"
#include "base/systrace.h"
#include "base/utils.h"
#include "class_linker.h"
#include "compiler_callbacks.h"
#include "dex/class_accessor-inl.h"
#include "dex/class_reference.h"
#include "dex/descriptors_names.h"
#include "dex/dex_file-inl.h"
#include "dex/dex_file_annotations.h"
#include "handle.h"
#include "handle_scope-inl.h"
#include "method_verifier-inl.h"
#include "mirror/class-inl.h"
#include "mirror/dex_cache.h"
#include "runtime.h"
#include "thread.h"
#include "verifier/method_verifier.h"
#include "verifier/reg_type_cache.h"
#include "verifier_compiler_binding.h"

namespace art HIDDEN {
namespace verifier {

using android::base::StringPrintf;

// We print a warning blurb about "dx --no-optimize" when we find monitor-locking issues. Make
// sure we only print this once.
static bool gPrintedDxMonitorText = false;

static constexpr bool kEnforcePermittedSubclassesChecks =
    com::android::art::flags::enforce_permitted_subclasses_checks();

static void UpdateMethodFlags(uint32_t method_index,
                              Handle<mirror::Class> klass,
                              Handle<mirror::DexCache> dex_cache,
                              CompilerCallbacks* callbacks,
                              int error_types)
    REQUIRES_SHARED(Locks::mutator_lock_) {
  if (callbacks != nullptr && !CanCompilerHandleVerificationFailure(error_types)) {
    MethodReference ref(dex_cache->GetDexFile(), method_index);
    callbacks->AddUncompilableMethod(ref);
  }
  if (klass == nullptr) {
    DCHECK(Runtime::Current()->IsAotCompiler());
    // Flags will be set at runtime.
    return;
  }

  // Mark methods with DontCompile/MustCountLocks flags.
  ClassLinker* const linker = Runtime::Current()->GetClassLinker();
  ArtMethod* method =
      klass->FindClassMethod(dex_cache.Get(), method_index, linker->GetImagePointerSize());
  DCHECK(method != nullptr);
  DCHECK(method->GetDeclaringClass() == klass.Get());
  if (!CanCompilerHandleVerificationFailure(error_types)) {
    method->SetDontCompile();
  }
  if ((error_types & VerifyError::VERIFY_ERROR_LOCKING) != 0) {
    method->SetMustCountLocks();
  }
}

class PermittedSubclassesVisitor : public annotations::AnnotationVisitor {
 public:
  explicit PermittedSubclassesVisitor(const DexFile* dex_file) : dex_file_(dex_file) {}

  annotations::VisitorStatus VisitAnnotation(const char* annotation_descriptor,
                                             DexFile::DexVisibility visibility) override {
    if (strcmp(annotation_descriptor, "Ldalvik/annotation/PermittedSubclasses;") == 0 &&
        visibility == DexFile::DexVisibility::kSystem) {
      return annotations::VisitorStatus::kVisitInner;
    }
    return annotations::VisitorStatus::kVisitNext;
  }

  annotations::VisitorStatus VisitAnnotationElement(const char* element_name,
                                                    uint8_t type,
                                                    const JValue& value) override {
    UNUSED(value);
    if (strcmp(element_name, "value") == 0 && type == DexFile::kDexAnnotationArray) {
      return annotations::VisitorStatus::kVisitInner;
    }
    return annotations::VisitorStatus::kVisitBreak;
  }

  annotations::VisitorStatus VisitArrayElement(uint8_t depth,
                                               uint32_t index,
                                               uint8_t type,
                                               const JValue& value) override {
    UNUSED(index);
    if (depth == 0 && type == DexFile::kDexAnnotationType) {
      dex::TypeIndex type_idx(value.GetI());
      permitted_subclasses_descriptors_.push_back(
          std::string(dex_file_->GetTypeDescriptor(type_idx)));
      return annotations::VisitorStatus::kVisitNext;
    }
    return annotations::VisitorStatus::kVisitBreak;
  }

  const std::vector<std::string>& GetPermittedSubclassesDescriptors() const {
    return permitted_subclasses_descriptors_;
  }

 private:
  const DexFile* dex_file_;
  std::vector<std::string> permitted_subclasses_descriptors_;
};

static bool VerifyPermittedSubclassRelation(
    const DexFile* dex_file,
    Handle<mirror::Class> klass,
    Handle<mirror::Class> parent,
    const std::vector<std::string>& parent_permitted_subclasses,
    Handle<mirror::ClassLoader> class_loader,
    const dex::ClassDef& class_def,
    const char* parent_type,
    std::string* error) REQUIRES_SHARED(Locks::mutator_lock_) {
  DCHECK_EQ(klass->GetClassLoader(), class_loader.Get());
  // During JVMTI class redefinition, the verifier may be run on the old class object
  // (which still points to the old ClassDef in the old DexFile) but with a new
  // DexFile and ClassDef. In this case, the ClassDef pointers will not match,
  // and the DexFile pointers will differ. We allow them to differ only
  // during redefinition, which is indicated by the DexFile pointers differing.
  const bool is_redefinition = (&klass->GetDexFile() != dex_file);
  DCHECK(klass->GetClassDef() == &class_def || is_redefinition);

  if (parent->GetClassLoader() != class_loader.Get()) {
    *error = "Verifier rejected class ";
    *error += PrettyDescriptor(dex_file->GetClassDescriptor(class_def));
    *error += ": parent ";
    *error += parent_type;
    *error += " ";
    *error += PrettyDescriptor(parent->GetDescriptor(nullptr));
    *error += " has a different class loader.";
    return false;
  }

  const char* klass_descriptor = dex_file->GetClassDescriptor(class_def);
  bool found = false;
  for (const std::string& permitted_subclass : parent_permitted_subclasses) {
    if (permitted_subclass == klass_descriptor) {
      found = true;
      break;
    }
  }
  if (!found) {
    *error = "Verifier rejected class ";
    *error += PrettyDescriptor(klass_descriptor);
    *error += ": parent ";
    *error += parent_type;
    *error += " ";
    *error += PrettyDescriptor(parent->GetDescriptor(nullptr));
    *error += " defines permitted subclasses, but does not permit the current class.";
    return false;
  }

  // Verify that the class is either in the same package as the parent, or public.
  if (!klass->IsInSamePackage(parent.Get()) && !klass->IsPublic()) {
    *error = "Verifier rejected class ";
    *error += PrettyDescriptor(klass_descriptor);
    *error += ": Class is not in the same package as parent ";
    *error += parent_type;
    *error += " ";
    *error += PrettyDescriptor(parent->GetDescriptor(nullptr));
    *error += " and is not public.";
    return false;
  }

  return true;
}

static bool GetPermittedSubclasses(const DexFile* dex_file,
                                   const dex::ClassDef* class_def,
                                   Handle<mirror::Class> klass,
                                   std::vector<std::string>* out_subclasses,
                                   std::string* error) REQUIRES_SHARED(Locks::mutator_lock_) {
  if (class_def == nullptr) {
    out_subclasses->clear();
    return true;
  }
  PermittedSubclassesVisitor visitor(dex_file);
  annotations::VisitClassAnnotations(*dex_file, *class_def, klass, &visitor);
  if (visitor.HasError()) {
    *error = "Error parsing permitted subclasses for ";
    *error += PrettyDescriptor(dex_file->GetClassDescriptor(*class_def));
    *error += ": ";
    *error += visitor.GetErrorMsg();
    return false;
  }
  *out_subclasses = visitor.GetPermittedSubclassesDescriptors();
  return true;
}

static bool VerifyPermittedSubclasses(const DexFile* dex_file,
                                      Handle<mirror::Class> klass,
                                      Handle<mirror::ClassLoader> class_loader,
                                      const dex::ClassDef& class_def,
                                      std::string* error) REQUIRES_SHARED(Locks::mutator_lock_) {
  if (!kEnforcePermittedSubclassesChecks) {
    return true;
  }

  if (klass == nullptr) {
    // During AOT klass can be null
    return true;
  }

  if (klass->IsEnum()) {
    // Enums cannot be sealed
    return true;
  }

  DCHECK_EQ(klass->GetClassLoader(), class_loader.Get());
  // During JVMTI class redefinition, the verifier may be run on the old class object
  // (which still points to the old ClassDef in the old DexFile) but with a new
  // DexFile and ClassDef. In this case, the ClassDef pointers will not match,
  // and the DexFile pointers will differ. We allow them to differ only
  // during redefinition, which is indicated by the DexFile pointers differing.
  const bool is_redefinition = (&klass->GetDexFile() != dex_file);
  DCHECK(klass->GetClassDef() == &class_def || is_redefinition);

  StackHandleScope<3> hs(Thread::Current());

  // Check if the class itself is sealed and has permitted subclasses.
  std::vector<std::string> permitted_subclasses;
  if (!GetPermittedSubclasses(dex_file, &class_def, klass, &permitted_subclasses, error)) {
    return false;
  }

  if (!permitted_subclasses.empty()) {
    // A class must not be final if it has permitted subclasses.
    if ((class_def.access_flags_ & kAccFinal) != 0) {
      *error = "Verifier rejected class ";
      *error += PrettyDescriptor(dex_file->GetClassDescriptor(class_def));
      *error += ": Class is final and defines permitted subclasses.";
      return false;
    }
  }

  // Iterate through direct parent classes and interfaces and check that they don't have
  // permitted subclasses defined.
  // First, check parent class.
  Handle<mirror::Class> h_parent(hs.NewHandle(klass->GetSuperClass()));
  if (h_parent != nullptr) {
    std::vector<std::string> parent_permitted_subclasses;
    if (!GetPermittedSubclasses(&h_parent->GetDexFile(),
                                h_parent->GetClassDef(),
                                h_parent,
                                &parent_permitted_subclasses,
                                error)) {
      return false;
    }

    if (!parent_permitted_subclasses.empty()) {
      if (!VerifyPermittedSubclassRelation(dex_file,
                                           klass,
                                           h_parent,
                                           parent_permitted_subclasses,
                                           class_loader,
                                           class_def,
                                           "class",
                                           error)) {
        return false;
      }
    }
  }

  // Now, check interfaces.
  size_t num_interfaces = klass->NumDirectInterfaces();
  if (num_interfaces > 0) {
    MutableHandle<mirror::Class> h_interface(hs.NewHandle<mirror::Class>(nullptr));
    for (size_t i = 0; i < num_interfaces; ++i) {
      h_interface.Assign(klass->GetDirectInterface(i));
      DCHECK(h_interface != nullptr);

      std::vector<std::string> interface_permitted_subclasses;
      if (!GetPermittedSubclasses(&h_interface->GetDexFile(),
                                  h_interface->GetClassDef(),
                                  h_interface,
                                  &interface_permitted_subclasses,
                                  error)) {
        return false;
      }

      if (!interface_permitted_subclasses.empty()) {
        if (!VerifyPermittedSubclassRelation(dex_file,
                                             klass,
                                             h_interface,
                                             interface_permitted_subclasses,
                                             class_loader,
                                             class_def,
                                             "interface",
                                             error)) {
          return false;
        }
      }
    }
  }
  return true;
}

FailureKind ClassVerifier::VerifyClass(Thread* self,
                                       VerifierDeps* verifier_deps,
                                       const DexFile* dex_file,
                                       Handle<mirror::Class> klass,
                                       Handle<mirror::DexCache> dex_cache,
                                       Handle<mirror::ClassLoader> class_loader,
                                       const dex::ClassDef& class_def,
                                       CompilerCallbacks* callbacks,
                                       HardFailLogMode log_level,
                                       uint32_t api_level,
                                       std::string* error) {
  // A class must not be abstract and final.
  if ((class_def.access_flags_ & (kAccAbstract | kAccFinal)) == (kAccAbstract | kAccFinal)) {
    *error = "Verifier rejected class ";
    *error += PrettyDescriptor(dex_file->GetClassDescriptor(class_def));
    *error += ": class is abstract and final.";
    return FailureKind::kHardFailure;
  }

  // Note that `klass` can be a redefined class, not in the loader's table yet.
  // Therefore, we do not use it for class resolution, but only when needing to
  // update its methods' flags.
  ClassAccessor accessor(*dex_file, class_def);
  SCOPED_TRACE << "VerifyClass " << PrettyDescriptor(accessor.GetDescriptor());
  metrics::AutoTimer timer{GetMetrics()->ClassVerificationTotalTime()};

  if (!VerifyPermittedSubclasses(dex_file, klass, class_loader, class_def, error)) {
    if (callbacks != nullptr) {
      ClassReference ref(dex_file, dex_file->GetIndexForClassDef(class_def));
      callbacks->ClassRejected(ref);
    }
    return FailureKind::kHardFailure;
  }

  int64_t previous_method_idx[2] = { -1, -1 };
  MethodVerifier::FailureData failure_data;
  ClassLinker* const linker = Runtime::Current()->GetClassLinker();

  if (accessor.NumMethods() != 0u) {
    ArenaPool* arena_pool = Runtime::Current()->GetArenaPool();
    RegTypeCache reg_types(self, linker, arena_pool, class_loader, dex_file);
    for (const ClassAccessor::Method& method : accessor.GetMethods()) {
      int64_t* previous_idx = &previous_method_idx[method.IsStaticOrDirect() ? 0u : 1u];
      self->AllowThreadSuspension();
      const uint32_t method_idx = method.GetIndex();
      if (method_idx == *previous_idx) {
        // smali can create dex files with two encoded_methods sharing the same method_idx
        // http://code.google.com/p/smali/issues/detail?id=119
        continue;
      }
      *previous_idx = method_idx;
      std::string hard_failure_msg;
      MethodVerifier::FailureData result =
          MethodVerifier::VerifyMethod(self,
                                       arena_pool,
                                       &reg_types,
                                       verifier_deps,
                                       method_idx,
                                       dex_cache,
                                       class_def,
                                       method.GetCodeItem(),
                                       method.GetAccessFlags(),
                                       log_level,
                                       api_level,
                                       Runtime::Current()->IsAotCompiler(),
                                       &hard_failure_msg);
      if (result.kind == FailureKind::kHardFailure) {
        if (failure_data.kind == FailureKind::kHardFailure) {
          // If we logged an error before, we need a newline.
          *error += "\n";
        } else {
          // If we didn't log a hard failure before, print the header of the message.
          *error += "Verifier rejected class ";
          *error += PrettyDescriptor(dex_file->GetClassDescriptor(class_def));
          *error += ":";
        }
        *error += " ";
        *error += hard_failure_msg;
      } else if (result.kind != FailureKind::kNoFailure) {
        UpdateMethodFlags(method.GetIndex(), klass, dex_cache, callbacks, result.types);
        if ((result.types & VerifyError::VERIFY_ERROR_LOCKING) != 0) {
          // Print a warning about expected slow-down.
          // Use a string temporary to print one contiguous warning.
          std::string tmp =
              StringPrintf("Method %s failed lock verification and will run slower.",
                           dex_file->PrettyMethod(method.GetIndex()).c_str());
          if (!gPrintedDxMonitorText) {
            tmp +=
                "\nCommon causes for lock verification issues are non-optimized dex code\n"
                "and incorrect proguard optimizations.";
            gPrintedDxMonitorText = true;
          }
          LOG(WARNING) << tmp;
        }
      }

      // Merge the result for the method into the global state for the class.
      failure_data.Merge(result);
    }
  }
  uint64_t elapsed_time_microseconds = timer.Stop();
  VLOG(verifier) << "VerifyClass took " << PrettyDuration(UsToNs(elapsed_time_microseconds))
                 << ", class: " << PrettyDescriptor(dex_file->GetClassDescriptor(class_def));

  GetMetrics()->ClassVerificationCount()->AddOne();

  GetMetrics()->ClassVerificationTotalTimeDelta()->Add(elapsed_time_microseconds);
  GetMetrics()->ClassVerificationCountDelta()->AddOne();

  if (failure_data.kind == verifier::FailureKind::kHardFailure && callbacks != nullptr) {
    ClassReference ref(dex_file, dex_file->GetIndexForClassDef(class_def));
    callbacks->ClassRejected(ref);
  }

  return failure_data.kind;
}

}  // namespace verifier
}  // namespace art
