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

#ifndef ART_OATDUMP_PROGUARD_MAP_H_
#define ART_OATDUMP_PROGUARD_MAP_H_

#include <string>
#include <unordered_map>
#include <vector>

namespace art {

class ProguardMap {
 public:
  ProguardMap() = default;
  ~ProguardMap() = default;

  static std::string ExtractReturnType(const std::string& dex_sig);

  bool ParseMapFile(const std::string& map_filename);

  std::string GetOriginalClassName(const std::string& obfuscated_class_name,
                                   bool* was_deobfuscated) const;
  std::string GetOriginalMethodName(const std::string& obfuscated_class_name,
                                    const std::string& obfuscated_method_name,
                                    const std::string& deobf_signature,
                                    const std::string& deobf_return_type,
                                    bool* was_deobfuscated) const;
  std::string GetOriginalMethodSignature(const std::string& obfuscated_class_name,
                                         const std::string& obfuscated_method_name,
                                         const std::string& signature,
                                         bool* was_deobfuscated) const;
  std::string GetOriginalFieldName(const std::string& obfuscated_class_name,
                                   const std::string& obfuscated_field_name,
                                   const std::string& expected_type,
                                   bool* was_deobfuscated) const;

  std::string DexSigToProguardSig(const std::string& dex_sig) const;

 private:
  struct FieldInfo {
    std::string original_name;
    std::string original_type;
  };

  struct MethodInfo {
    std::string original_name;
    std::string original_return_type;
    std::vector<std::string> original_arg_types;
    std::string original_signature;

    std::string GetDeobfuscatedSignature() const {
      std::string sig = original_return_type + " (";
      for (size_t i = 0; i < original_arg_types.size(); ++i) {
        sig += original_arg_types[i];
        if (i < original_arg_types.size() - 1) {
          sig += ", ";
        }
      }
      sig += ")";
      return sig;
    }
  };

  struct ClassMapping {
    std::string original_name;
    // obfuscated_name -> list of FieldInfo
    std::unordered_map<std::string, std::vector<FieldInfo>> fields;
    // obfuscated_name -> list of MethodInfo
    std::unordered_map<std::string, std::vector<MethodInfo>> methods;
  };

  // obfuscated_class_name -> ClassMapping
  std::unordered_map<std::string, ClassMapping> class_map_;
};

}  // namespace art

#endif  // ART_OATDUMP_PROGUARD_MAP_H_
