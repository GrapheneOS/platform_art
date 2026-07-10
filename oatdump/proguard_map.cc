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

#include "proguard_map.h"

#include <fstream>
#include <regex>
#include <sstream>
#include <string_view>
#include <vector>

#include "android-base/logging.h"
#include "android-base/strings.h"
#include "dex/descriptors_names.h"
#include "dex/dex_file-inl.h"

namespace art {

std::string ProguardMap::ExtractReturnType(const std::string& dex_sig) {
  size_t close_paren = dex_sig.rfind(')');
  if (close_paren == std::string::npos || close_paren == dex_sig.length() - 1) {
    // Invalid or no return type
    return "";
  }
  return dex_sig.substr(close_paren + 1);
}

// Strips line number prefixes and suffixes from a member mapping line.
std::string StripLineNumbers(const std::string& line) {
  size_t start = 0;
  // Efficiently find the end of the line number prefix (e.g., "1:4:" or "1:")
  // Note: Using std::regex_match here was a bottleneck.
  for (size_t i = 0; i < line.length(); ++i) {
    if (isdigit(line[i])) {
      continue;
    } else if (line[i] == ':') {
      start = i + 1;
    } else {
      break;
    }
  }

  size_t end = line.length();
  // Efficiently find the start of the line number suffix (e.g., ":9:9" or ":9")
  for (size_t i = line.length(); i > start; --i) {
    char c = line[i - 1];
    if (isdigit(c)) {
      continue;
    } else if (c == ':') {
      end = i - 1;
    } else {
      break;
    }
  }

  if (start >= end) {
    return "";
  }
  return android::base::Trim(line.substr(start, end - start));
}

// Converts a DEX method descriptor to a Proguard-like signature string.
// Example: (ILjava/lang/String;)V -> (int,java.lang.String)
std::string ProguardMap::DexSigToProguardSig(const std::string& dex_sig) const {
  if (dex_sig.empty() || dex_sig[0] != '(') {
    // Invalid DEX signature
    return "";
  }

  std::string proguard_sig = "(";
  size_t i = 1;
  bool first = true;
  while (i < dex_sig.length() && dex_sig[i] != ')') {
    if (!first) {
      proguard_sig += ",";
    }
    first = false;

    size_t array_depth = 0;
    while (i < dex_sig.length() && dex_sig[i] == '[') {
      array_depth++;
      i++;
    }

    if (i >= dex_sig.length()) {
      return "";
    }

    size_t type_start = i;
    char type_char = dex_sig[i];
    size_t type_len = 0;

    switch (type_char) {
      case 'Z':
      case 'B':
      case 'C':
      case 'S':
      case 'I':
      case 'J':
      case 'F':
      case 'D':
        type_len = 1;
        i++;
        break;
      case 'L': {
        size_t semi_pos = dex_sig.find(';', i);
        if (semi_pos == std::string::npos) {
          // Malformed
          return "";
        }
        type_len = semi_pos - i + 1;
        i = semi_pos + 1;
        break;
      }
      default:
        // Malformed
        return "";
    }
    std::string type_desc = dex_sig.substr(type_start, type_len);
    std::string base_type = art::PrettyDescriptor(type_desc.c_str());

    bool unused = false;
    std::string deobf_base_type = GetOriginalClassName(base_type, &unused);
    proguard_sig += deobf_base_type;

    for (size_t j = 0; j < array_depth; ++j) {
      proguard_sig += "[]";
    }
  }
  proguard_sig += ")";
  return proguard_sig;
}

bool ProguardMap::ParseMapFile(const std::string& map_filename) {
  std::ifstream file(map_filename);
  if (!file.is_open()) {
    LOG(ERROR) << "Failed to open Proguard map file: " << map_filename;
    return false;
  }

  std::string line;
  ClassMapping* current_class_mapping = nullptr;
  std::regex class_regex("(.+) -> (.+):");

  while (std::getline(file, line)) {
    std::string trimmed_line = android::base::Trim(line);
    if (trimmed_line.empty() || trimmed_line[0] == '#') {
      continue;
    }

    if (!line.starts_with("    ")) {
      // Potential class mapping
      std::smatch match;
      if (std::regex_match(trimmed_line, match, class_regex)) {
        std::string original_name = android::base::Trim(match[1].str());
        std::string obfuscated_name = android::base::Trim(match[2].str());
        class_map_[obfuscated_name].original_name = original_name;
        current_class_mapping = &class_map_[obfuscated_name];
      } else {
        LOG(WARNING) << "Skipping malformed or non-class line: " << trimmed_line;
        current_class_mapping = nullptr;  // Reset context if format is not as expected
      }
    } else if (current_class_mapping != nullptr) {
      // Member mapping
      size_t arrow_pos = trimmed_line.find(" -> ");
      if (arrow_pos == std::string::npos) {
        LOG(WARNING) << "Skipping malformed member line (no arrow): " << trimmed_line;
        continue;
      }

      std::string original_part = StripLineNumbers(trimmed_line.substr(0, arrow_pos));
      std::string obfuscated_name = android::base::Trim(trimmed_line.substr(arrow_pos + 4));

      if (obfuscated_name.empty()) {
        LOG(WARNING) << "Skipping member line with empty obfuscated name: " << trimmed_line;
        continue;
      }

      size_t open_paren_pos = original_part.find('(');
      if (open_paren_pos == std::string::npos) {
        // Field mapping
        size_t space_pos = original_part.rfind(' ');
        if (space_pos == std::string::npos) {
          LOG(WARNING) << "Skipping malformed field with no type: " << trimmed_line;
          continue;
        }
        std::string original_field_type = android::base::Trim(original_part.substr(0, space_pos));
        std::string original_field_name = android::base::Trim(original_part.substr(space_pos + 1));

        FieldInfo field_info;
        field_info.original_name = original_field_name;
        field_info.original_type = original_field_type;

        current_class_mapping->fields[obfuscated_name].push_back(field_info);
      } else {
        // Method mapping
        size_t space_pos = original_part.rfind(' ', open_paren_pos);
        if (space_pos == std::string::npos) {
          LOG(WARNING) << "Skipping malformed method line (no space before paren): "
                       << trimmed_line;
          continue;
        }
        std::string original_return_type = android::base::Trim(original_part.substr(0, space_pos));
        std::string original_method_name = android::base::Trim(
            original_part.substr(space_pos + 1, open_paren_pos - (space_pos + 1)));
        size_t close_paren_pos = original_part.rfind(')');
        if (close_paren_pos == std::string::npos || close_paren_pos < open_paren_pos) {
          LOG(WARNING) << "Skipping malformed method line (mismatched parens): " << trimmed_line;
          continue;
        }
        std::string args_str = android::base::Trim(
            original_part.substr(open_paren_pos + 1, close_paren_pos - (open_paren_pos + 1)));

        MethodInfo method_info;
        method_info.original_name = original_method_name;
        method_info.original_return_type = original_return_type;

        if (!args_str.empty()) {
          method_info.original_arg_types = android::base::Split(args_str, ",");
        }

        // Store the signature as it appears in the map, but without spaces
        method_info.original_signature = "(" + args_str + ")";

        current_class_mapping->methods[obfuscated_name].push_back(method_info);
      }
    }
  }

  return true;
}

std::string ProguardMap::GetOriginalClassName(const std::string& obfuscated_class_name,
                                              bool* was_deobfuscated) const {
  if (obfuscated_class_name.empty()) {
    *was_deobfuscated = false;
    return "";
  }

  if (obfuscated_class_name.ends_with("[]")) {
    std::string_view base_name_sv(obfuscated_class_name);
    int array_dims = 0;
    while (base_name_sv.ends_with("[]")) {
      base_name_sv.remove_suffix(2);
      array_dims++;
    }

    // Recursively deobfuscate the base name.
    bool base_deobfuscated = false;
    std::string original_base_name =
        GetOriginalClassName(std::string(base_name_sv), &base_deobfuscated);
    *was_deobfuscated = base_deobfuscated;

    // Append the array brackets
    for (int i = 0; i < array_dims; ++i) {
      original_base_name += "[]";
    }
    return original_base_name;
  }

  // Non-array case: Lookup the obfuscated name directly.
  auto it = class_map_.find(obfuscated_class_name);
  if (it != class_map_.end()) {
    *was_deobfuscated = true;
    return it->second.original_name;
  }

  // If not found, return the original name.
  *was_deobfuscated = false;
  return obfuscated_class_name;
}

std::string ProguardMap::GetOriginalMethodName(const std::string& obfuscated_class_name,
                                               const std::string& obfuscated_method_name,
                                               const std::string& deobf_signature,
                                               const std::string& deobf_return_type,
                                               bool* was_deobfuscated) const {
  std::string proguard_lookup_name = obfuscated_class_name;
  std::replace(proguard_lookup_name.begin(), proguard_lookup_name.end(), '$', '.');

  auto class_it = class_map_.find(proguard_lookup_name);
  if (class_it != class_map_.end()) {
    auto method_it = class_it->second.methods.find(obfuscated_method_name);
    if (method_it != class_it->second.methods.end()) {
      for (const auto& method_info : method_it->second) {
        if (method_info.original_signature == deobf_signature &&
            method_info.original_return_type == deobf_return_type) {
          *was_deobfuscated = true;
          return method_info.original_name;
        }
      }
      // No match found
      std::string original_class_name = class_it->second.original_name;
      LOG(WARNING) << "No method match for " << original_class_name << " -> "
                   << obfuscated_method_name << " with sig: " << deobf_signature
                   << " ret: " << deobf_return_type;
    }
  }
  *was_deobfuscated = false;
  return obfuscated_method_name;
}

std::string ProguardMap::GetOriginalMethodSignature(const std::string& obfuscated_class_name,
                                                    const std::string& obfuscated_method_name,
                                                    const std::string& signature,
                                                    bool* was_deobfuscated) const {
  std::string proguard_lookup_name = obfuscated_class_name;
  std::replace(proguard_lookup_name.begin(), proguard_lookup_name.end(), '$', '.');

  auto class_it = class_map_.find(proguard_lookup_name);
  if (class_it != class_map_.end()) {
    auto method_it = class_it->second.methods.find(obfuscated_method_name);
    if (method_it != class_it->second.methods.end()) {
      std::string dex_args_sig = DexSigToProguardSig(signature);

      std::string dex_ret_type_desc = ExtractReturnType(signature);
      std::string dex_ret_type =
          dex_ret_type_desc.empty() ? "" : art::PrettyDescriptor(dex_ret_type_desc.c_str());
      bool unused = false;
      std::string deobf_dex_ret_type = GetOriginalClassName(dex_ret_type, &unused);
      // Convert to dots for comparison with map format
      for (const auto& method_info : method_it->second) {
        if (method_info.original_signature == dex_args_sig &&
            method_info.original_return_type == deobf_dex_ret_type) {
          *was_deobfuscated = true;
          return method_info.GetDeobfuscatedSignature();
        }
      }
    }
  }
  *was_deobfuscated = false;
  // Fallback: return the original DEX signature if no match
  return signature;
}

std::string ProguardMap::GetOriginalFieldName(const std::string& obfuscated_class_name,
                                              const std::string& obfuscated_field_name,
                                              const std::string& expected_type,
                                              bool* was_deobfuscated) const {
  auto class_it = class_map_.find(obfuscated_class_name);
  if (class_it != class_map_.end()) {
    auto field_it = class_it->second.fields.find(obfuscated_field_name);
    if (field_it != class_it->second.fields.end()) {
      for (const auto& field_info : field_it->second) {
        if (field_info.original_type == expected_type) {
          *was_deobfuscated = true;
          return field_info.original_name;
        }
      }
    }
  }
  *was_deobfuscated = false;
  return obfuscated_field_name;
}

}  // namespace art
