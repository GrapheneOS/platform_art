#!/usr/bin/env python3
#
# Copyright 2025, The Android Open Source Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#     http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
"""A script to generate a pprof report from Android OAT/ART (oatdump) files."""

import argparse
import gzip
import os
import re
import subprocess
import sys

# BEGIN profile_pb2 import
try:
  import profile_pb2
except ImportError:
  # Allow running the script from a checkout, not as a python_binary_host
  ANDROID_BUILD_TOP = os.environ.get('ANDROID_BUILD_TOP')
  if ANDROID_BUILD_TOP:
    import_path = ANDROID_BUILD_TOP + '/system/extras/simpleperf/scripts'
  else:
    import_path = os.getcwd() + '/system/extras/simpleperf/scripts'
  sys.path.append(import_path)
  import profile_pb2
# END profile_pb2 import

# Common file extensions for OAT/ODEX files.
OAT_FILE_EXTENSIONS = (
    '.odex',
    '.oat',
    '@classes.dex',
    '@classes.odex',
)

# For proguard map parsing.
_PROGUARD_CLASS_REGEX = re.compile(r'^(.*) -> (.*):')
_PROGUARD_METHOD_REGEX = re.compile(r'^\s+\S+\s+([^\s(]+)\(.*\)\s+->\s+(.*)')

# For .art oatdump parsing.
_ART_CLASS_OBJ_REGEX = re.compile(
    r'^\s*0x[0-9a-fA-F]+:\s+java\.lang\.Class\s+"(.*?)"'
)
_ART_CLASS_SIZE_REGEX = re.compile(r'^\s+classSize:\s+(\d+)')
_ART_NEXT_OBJECT_REGEX = re.compile(r'^\s*(0x[0-9a-fA-F]+):')
_ART_STATS_LINE_REGEX = re.compile(
    r'^\s*(.*?)\s+(\d+)\s+([\d.]+)(B|KB|MB|GB)\s+([\d.]+)%'
)

# For .oat/.odex oatdump parsing.
_OAT_DEX_FILE_REGEX = re.compile(r'^location:\s*(.*?)$')
_OAT_CLASS_REGEX = re.compile(r'^\s*[0-9a-fA-F]+:\s+L([^;]+);')
_OAT_METHOD_REGEX = re.compile(
    r'\s(?:[^\s.]+\.)*([a-zA-Z0-9_$<>]+\(.*\))\s+\(dex_method_idx='
)
_OAT_CODE_SIZE_REGEX = re.compile(r'^\s+CODE:.*size=(\d+)')

# For oat location parsing from `art pm dump`.
_PM_ART_DUMP_OAT_LOCATION_REGEX = re.compile(r'^\s*\[location is (.*?)\]$')


def run_command(command, decode=True):
  """Executes a shell command and returns its output, handling errors."""
  try:
    process = subprocess.run(
        command, check=True, capture_output=True, shell=True
    )
    if decode:
      return process.stdout.decode('utf-8', errors='ignore').strip()
    return process.stdout
  except subprocess.CalledProcessError as e:
    sys.stderr.write(
        f"Error running command: '{command}'\nStderr:"
        f" {e.stderr.decode('utf-8', errors='ignore')}\n"
    )
    return None


def file_exists_on_device(path):
  """Check if a file exists on the connected device."""
  output = run_command(f'adb shell "[ -f {path} ] && echo 1 || echo 0"')
  return output == '1' if output else False



def load_proguard_map(map_file_path):
  """Parse a Proguard map file and return a deobfuscation mapping."""
  mapping = {'classes': {}, 'methods': {}}
  current_class_map = None

  with open(map_file_path, 'r', encoding='utf-8', errors='ignore') as f:
    for line in f:
      class_match = _PROGUARD_CLASS_REGEX.match(line)
      if class_match:
        original_name, obfuscated_name = class_match.groups()
        mapping['classes'][obfuscated_name] = original_name
        current_class_map = {
            'obfuscated': obfuscated_name,
            'original': original_name,
        }
      elif current_class_map:
        method_match = _PROGUARD_METHOD_REGEX.match(line)
        if method_match:
          original_method, obfuscated_method = method_match.groups()
          full_obfuscated_key = (
              f"{current_class_map['obfuscated']}.{obfuscated_method}"
          )
          mapping['methods'][full_obfuscated_key] = original_method
  return mapping


def deobfuscate_descriptor(desc, proguard_map):
  """Converts raw descriptor to pretty name and deobfuscates it.

  Args:
    desc: The raw type descriptor string (e.g., "Ljava/lang/String;", "[I").
    proguard_map: A dictionary containing 'classes' mapping obfuscated class
      names to original names, or None if no proguard map is used.

  Returns:
    A string representing the deobfuscated pretty name of the descriptor.
  """
  array_depth = 0
  while desc.startswith('['):
    array_depth += 1
    desc = desc[1:]

  if desc.startswith('L') and desc.endswith(';'):
    pretty_name = desc[1:-1].replace('/', '.')
    if proguard_map:
      pretty_name = proguard_map['classes'].get(pretty_name, pretty_name)
    desc = pretty_name
  else:
    primitives = {
        'Z': 'boolean',
        'B': 'byte',
        'C': 'char',
        'S': 'short',
        'I': 'int',
        'J': 'long',
        'F': 'float',
        'D': 'double',
        'V': 'void',
    }
    desc = primitives.get(desc, desc)

  return desc + '[]' * array_depth


def split_package_and_class(class_name):
  """Splits fully qualified class name into (package, class_name) parts."""
  if '.' in class_name:
    return class_name.rsplit('.', 1)
  return 'default', class_name


def parse_art_method_line(line, proguard_map=None):
  """Parses ArtMethod line from image dump.

  Args:
    line: The line from the oatdump output to parse.
    proguard_map: An optional dictionary containing Proguard deobfuscation
      mappings for classes and methods.

  Returns:
    A tuple containing (package_name, class_name, method_signature) if the line
    is a valid ArtMethod entry, otherwise None.
  """
  if 'ArtMethod: ' not in line:
    return None

  _, pretty_name_part = line.split('ArtMethod: ', 1)

  pretty_name = pretty_name_part.strip()
  sig_part = pretty_name.split()[-1]

  if '(' not in sig_part:
    return None

  name_part, args_part = sig_part.split('(', 1)
  args_part = '(' + args_part

  if '.' not in name_part:
    return None

  class_part, method_name = name_part.rsplit('.', 1)

  if proguard_map:
    full_key = f'{class_part}.{method_name}'
    deobf_method = proguard_map['methods'].get(full_key)
    if deobf_method:
      method_name = deobf_method
    class_part = proguard_map['classes'].get(class_part, class_part)

  method_sig = method_name + args_part

  package, class_name = split_package_and_class(class_part)

  return package, class_name, method_sig


def _parse_art_image_section(
    lines_iterator,
    proguard_map,
    art_file,
    detailed_art_image,
    art_image_only,
):
  """Yields ART image tuples from the oatdump line iterator."""
  in_stats = False
  stats_section = None
  art_methods = []
  art_methods_size = 0
  class_objects = []
  class_objects_size = 0
  sum_class_sizes = 0
  current_class_name = None

  def parse_size(size_str, unit):
    val = float(size_str)
    multipliers = {'B': 1, 'KB': 1024, 'MB': 1024**2, 'GB': 1024**3}
    return int(val * multipliers.get(unit, 0))

  for line in lines_iterator:
    if line.startswith('OatDexFile:'):
      break

    if line.strip() == 'STATS:':
      in_stats = True
      stats_section = None
      continue

    if in_stats:
      indent = len(line) - len(line.lstrip())
      match = _ART_STATS_LINE_REGEX.match(line)
      if match:
        name, count, size_str, unit, percent = match.groups()
        name = name.strip()
        size = parse_size(size_str, unit)

        if name == 'ArtFile' and indent == 0:
          stats_section = 'ArtFile'
          continue
        elif name == 'Objects' and indent == 0:
          stats_section = 'Objects'
          continue
        elif name == 'OatFile' and indent == 0:
          in_stats = False
          stats_section = None
          if art_image_only:
            break
          continue

        if stats_section == 'ArtFile':
          if name == 'ArtMethods' and detailed_art_image:
            art_methods_size = size
            continue
          elif name != 'Objects':
            yield (
                art_file,
                'art-image',
                'Sections',
                name,
                '[overhead]',
                size,
            )
        elif stats_section == 'Objects':
          deobf_name = deobfuscate_descriptor(name, proguard_map)
          if deobf_name == 'java.lang.Class' and detailed_art_image:
            class_objects_size = size
            continue

          package, clazz = split_package_and_class(deobf_name)

          yield (
              art_file,
              'art-image',
              package,
              clazz,
              '[instances]',
              size,
          )
      else:
        if 'OAT LOCATION:' in line:
          in_stats = False
          stats_section = None
          if art_image_only:
            break
      continue

    if detailed_art_image:
      if 'ArtMethod: ' in line:
        method_info = parse_art_method_line(line, proguard_map)
        if method_info:
          art_methods.append(method_info)
          continue

      if 'java.lang.Class' in line:
        class_obj_match = _ART_CLASS_OBJ_REGEX.match(line)
        if class_obj_match:
          current_class_name = class_obj_match.group(1)
          continue

      if current_class_name:
        if 'classSize:' in line:
          size_match = _ART_CLASS_SIZE_REGEX.match(line)
          if size_match:
            class_size = int(size_match.group(1))
            class_objects.append((current_class_name, class_size))
            sum_class_sizes += class_size
            current_class_name = None
            continue
        elif _ART_NEXT_OBJECT_REGEX.match(line):
          current_class_name = None

  if detailed_art_image and art_methods and art_methods_size:
    method_size = int(art_methods_size / len(art_methods))
    for package, class_name, method_sig in art_methods:
      yield (
          art_file,
          'art-image',
          package,
          class_name,
          f'[method-metadata].{method_sig}',
          method_size,
      )

  if detailed_art_image and class_objects and class_objects_size:
    for class_name, size in class_objects:
      deobf_name = class_name
      if proguard_map:
        deobf_name = proguard_map['classes'].get(class_name, class_name)

      package, clazz = split_package_and_class(deobf_name)

      yield (
          art_file,
          'art-image',
          package,
          clazz,
          '[class-object]',
          size,
      )

    diff = class_objects_size - sum_class_sizes
    if diff > 0:
      yield (
          art_file,
          'art-image',
          'default',
          '(unattributed)',
          '[class-object]',
          diff,
      )


def stream_and_parse_oatdump(
    image_files,
    proguard_map=None,
    is_host_file=False,
    art_image_output='none',
    art_image_only=False,
):
  """Yields (image_file, dex_file|art_image, package, class, method, size) tuples from oatdump."""
  include_art_image = art_image_output != 'none'
  detailed_art_image = art_image_output == 'full'
  current_dex_file = None
  current_obfuscated_class_name = None
  current_method_name = None

  for oat_path, art_path in image_files:
    print(f'Parsing {oat_path}...')
    current_oat_file = oat_path
    # Provide a placeholder `.art` file for cases where we might have .art
    # details without an associated artifact path (e.g., host oatdump output).
    current_art_file = art_path or os.path.splitext(oat_path)[0] + '.art'
    process = None

    if is_host_file:
      try:
        lines_iterator = open(oat_path, 'r', encoding='utf-8', errors='ignore')
      except FileNotFoundError:
        sys.stderr.write(f'Error: Oatdump file not found at {oat_path}.\n')
        continue
    else:
      app_image_arg = f'--app-image={art_path} ' if art_path else ''
      oatdump_command = (
          f'adb shell oatdump {app_image_arg} --oat-file={oat_path} '
          '--no-disassemble --no-dump:vmap'
      )
      process = subprocess.Popen(
          oatdump_command,
          shell=True,
          stdout=subprocess.PIPE,
          stderr=subprocess.PIPE,
          text=True,
          errors='ignore',
      )
      lines_iterator = process.stdout

    if include_art_image:
      yield from _parse_art_image_section(
          lines_iterator,
          proguard_map,
          current_art_file,
          detailed_art_image,
          art_image_only,
      )

    if art_image_only:
      # As an optimization, skip parsing the rest of the oatdump and exit early.
      # TODO(b/493255920): Refine oatdump to allow streamlined .art output
      # based on the requested dump details.
      if process:
        process.terminate()
        process.wait()
        process = None
      if is_host_file and lines_iterator:
        lines_iterator.close()
      continue

    for line in lines_iterator:
      if line.startswith('location:'):
        oat_dex_file_match = _OAT_DEX_FILE_REGEX.match(line)
        if oat_dex_file_match:
          current_dex_file = oat_dex_file_match.group(1)
          current_obfuscated_class_name = None
          current_method_name = None
          continue

      if current_dex_file:
        class_match = _OAT_CLASS_REGEX.match(line)
        if class_match:
          current_obfuscated_class_name = class_match.group(1).replace(
              '/', '.'
          )
          current_method_name = None
          continue

      if current_obfuscated_class_name:
        if 'dex_method_idx=' in line:
          method_match = _OAT_METHOD_REGEX.search(line)
          if method_match:
            current_method_name = method_match.group(1)
            continue

      if not current_method_name:
        continue

      if 'CODE:' not in line:
        continue

      size_match = _OAT_CODE_SIZE_REGEX.match(line)
      if not size_match:
        continue

      code_size = int(size_match.group(1))
      if code_size > 0:
        class_to_process = current_obfuscated_class_name
        method_to_process = current_method_name

        if proguard_map:
          class_to_process = proguard_map['classes'].get(
              current_obfuscated_class_name, current_obfuscated_class_name
          )

          method_name_part = method_to_process.split('(')[0]
          params = method_to_process[len(method_name_part) :]
          full_obfuscated_key = (
              f'{current_obfuscated_class_name}.{method_name_part}'
          )

          deobfuscated_method_name = proguard_map['methods'].get(
              full_obfuscated_key
          )
          if deobfuscated_method_name:
            method_to_process = deobfuscated_method_name + params

        package, class_name = split_package_and_class(class_to_process)
        if package and class_name and method_to_process:
          yield (
              current_oat_file,
              current_dex_file,
              package,
              class_name,
              method_to_process,
              code_size,
          )

      current_method_name = None

    if is_host_file and lines_iterator:
      lines_iterator.close()

    if process:
      stderr_output = process.stderr.read()
      if process.wait() != 0:
        sys.stderr.write(
            f'Warning: Failed to get oatdump for {oat_path}.\nStderr:'
            f' {stderr_output}\n'
        )


def generate_pprof_report(data, output_path, dex_file_oriented, argv):
  """Generates a pprof file from the parsed oatdump data."""
  profile = profile_pb2.Profile()
  # Use a dictionary for efficient string-to-ID mapping and a list to maintain
  # the order for the protobuf string table.
  string_to_id = {'': 0}
  id_to_string = ['']
  functions = {}
  locations = {}
  mappings = {}

  def get_string_id(s):
    """Adds a string to the string table and returns its ID."""
    string_id = string_to_id.get(s)
    if string_id is None:
      new_id = len(id_to_string)
      string_to_id[s] = new_id
      id_to_string.append(s)
      string_id = new_id
    return string_id

  st_size = profile.sample_type.add()
  st_size.type = get_string_id('space')
  st_size.unit = get_string_id('bytes')

  for oat_file, dex_file, package_name, class_name, method_name, size in data:
    if size == 0:
      continue

    sample = profile.sample.add()
    sample.value.append(size)

    # Generate a stack trace for the sample with the following hierarchy:
    #   - Oat file path (to identify where the code comes from)
    #   - [Optional] Dex file path (to identify where the dex code comes from)
    #   - Package name parts, e.g. 'android', 'app'
    #   - Class name, e.g. 'Activity'
    #   - Fully qualified method name, e.g. 'android.app.Activity.onCreate(android.os.Bundle)'
    stack_frames = []
    stack_frames.append((oat_file, os.path.basename(oat_file)))
    if dex_file_oriented:
      stack_frames.append((dex_file, dex_file))
    package_parts = package_name.split('.')
    current_package = ''
    for part in package_parts:
      current_package = f'{current_package}.{part}' if current_package else part
      stack_frames.append((current_package, current_package))
    full_class_name = f'{current_package}.{class_name}'
    stack_frames.append((full_class_name, full_class_name))
    full_method_name = f'{package_name}.{class_name}.{method_name}'
    stack_frames.append((full_method_name, full_method_name))

    location_ids = []

    if oat_file not in mappings:
      mapping = profile.mapping.add()
      mapping.id = len(profile.mapping)
      mapping.filename = get_string_id(oat_file)
      mappings[oat_file] = mapping.id
    mapping_id = mappings[oat_file]

    for i, (unique_id, label) in enumerate(stack_frames):
      func_key = (oat_file, unique_id)
      if func_key not in functions:
        func = profile.function.add()
        func.id = len(profile.function)
        func.name = get_string_id(label)
        func.filename = get_string_id(oat_file)
        functions[func_key] = func.id

      func_id = functions[func_key]

      loc_key = (func_id, mapping_id)
      if loc_key not in locations:
        loc = profile.location.add()
        loc.id = len(profile.location)
        loc.mapping_id = mapping_id
        line = loc.line.add()
        line.function_id = func_id
        locations[loc_key] = loc.id

      location_ids.append(locations[loc_key])

    sample.location_id.extend(reversed(location_ids))

  comment = f"{os.path.basename(argv[0])} {' '.join(argv[1:])}"
  profile.comment.append(get_string_id(comment))
  profile.string_table.extend(id_to_string)

  with gzip.open(output_path, 'wb') as f:
    f.write(profile.SerializeToString())


def _resolve_image_files(oat_files, art_required=False):
  """Resolves companion .art files for a list of oat files."""
  image_files = []
  for oat in oat_files:
    art = None
    art_candidate = os.path.splitext(oat)[0] + '.art'
    if file_exists_on_device(art_candidate):
      art = art_candidate
    elif art_required:
      sys.stderr.write(
          f'Error: Could not find matching .art file for {oat} on device.\n'
      )
      sys.exit(1)
    else:
      sys.stderr.write(
          f'Warning: Could not find matching .art file for {oat} on device. '
          'Falling back to OAT-only.\n'
      )
    image_files.append((oat, art))
  return image_files


def get_oat_files_for_package(package_name):
  """Finds all OAT/ODEX files for a given package under the primary ABI."""
  command_output = run_command(f'adb shell pm art dump {package_name}')
  if not command_output:
    sys.stderr.write(f'Error: Could not find oat file for {package_name}.\n')
    return []

  paths = set()
  expect_location_for_primary_abi = False

  for line in command_output.splitlines():
    if expect_location_for_primary_abi:
      location_match = _PM_ART_DUMP_OAT_LOCATION_REGEX.search(line)
      if location_match:
        location = location_match.group(1)
        if location.endswith(OAT_FILE_EXTENSIONS):
          paths.add(location)
        expect_location_for_primary_abi = False
    elif '[primary-abi]' in line:
      expect_location_for_primary_abi = True
      continue

  if not paths:
    sys.stderr.write(f'Error: Failed to parse art dump for {package_name}:\n')
    sys.stderr.write(command_output)
    sys.stderr.write('\n')
    return None
  return list(paths)


def get_oat_files_for_process(process_identifier):
  """Finds all .oat and .odex files for a given process name or PID."""
  pid = run_command(f'adb shell pidof -s {process_identifier}')
  if not pid:
    sys.stderr.write(f'Error: Could not find PID for "{process_identifier}".\n')
    return None

  maps_content = run_command(f'adb shell cat /proc/{pid}/maps')
  if not maps_content:
    sys.stderr.write(f'Error: Could not read maps for PID {pid}.\n')
    return None

  oat_files = set()
  for line in maps_content.splitlines():
    path = line.split()[-1]
    if path.endswith(OAT_FILE_EXTENSIONS):
      oat_files.add(path)
  return list(oat_files)


def ensure_adb_root():
  """Ensures adb connection has root access.

  Raises:
    subprocess.CalledProcessError: If an adb command fails.
    FileNotFoundError: If 'adb' command is not found.
    SystemExit: If root access cannot be obtained.
  """
  try:
    # Attempt to restart adbd as root. This command will block until adbd restarts.
    run_command('adb root')
    # Wait for the device to reconnect after adb root.
    run_command('adb wait-for-device')
    # Verify root access by checking the user ID.
    result_id = run_command('adb shell id -u')
    if result_id != '0':
      sys.stderr.write(
          'Error: Failed to get root access via adb. Please ensure your device'
          ' is rooted or adbd can be restarted as root.\n'
      )
      sys.exit(1)
  except subprocess.CalledProcessError as e:
    command = e.cmd if isinstance(e.cmd, str) else ' '.join(e.cmd)
    sys.stderr.write(
        f'Error: adb command failed during root check. Is adb installed and'
        f' device connected?\n'
    )
    sys.stderr.write(f'Command: {command}\n')
    sys.stderr.write(f'Stderr: {e.stderr}\n')
    sys.exit(1)
  except FileNotFoundError:
    sys.stderr.write(
        "Error: 'adb' command not found. Please ensure adb is in your PATH.\n"
    )
    sys.exit(1)


def main(argv):
  parser = argparse.ArgumentParser(
      description='Generate a pprof report from Android OAT files.'
  )
  group = parser.add_mutually_exclusive_group(required=True)
  group.add_argument(
      '--package', help='Package name of the app on the connected device.'
  )
  group.add_argument(
      '--process', help='Process name or PID on the connected device.'
  )
  group.add_argument(
      '--oatdump-file', help='Path to a single oatdump output file on the host.'
  )

  parser.add_argument(
      '--output',
      default='oatdump_report.pprof',
      help='Path to save the generated pprof file.',
  )
  parser.add_argument(
      '--map', help='Optional path to a Proguard deobfuscation map file.'
  )
  parser.add_argument(
      '--dex-file-oriented',
      action='store_true',
      help='If set, groups the flame graph by dex files.',
  )
  parser.add_argument(
      '--art-image-output',
      choices=['none', 'summary', 'full'],
      default='none',
      help='Level of detail for .art app image output.',
  )
  parser.add_argument(
      '--art-image-only',
      action='store_true',
      help='Only include ART image data, ignore OAT compiled code.',
  )
  args = parser.parse_args(argv)

  # If we only want ART image output, switch the default to full detail. This
  # avoids needing to specify both --art-image-output + --art-image-only flags.
  if args.art_image_only and args.art_image_output == 'none':
    args.art_image_output = 'full'

  is_host = False
  include_art = args.art_image_output != 'none'
  art_required = args.art_image_only

  image_files = []  # List of (oat_path, art_path)
  if args.oatdump_file:
    is_host = True
    image_files = [(args.oatdump_file, None)]
  else:
    ensure_adb_root()
    oat_files = []
    if args.package:
      oat_files = get_oat_files_for_package(args.package)
    elif args.process:
      oat_files = get_oat_files_for_process(args.process)

    if include_art:
      image_files = _resolve_image_files(oat_files, art_required)
    else:
      image_files = [(oat, None) for oat in oat_files]

  if not image_files:
    sys.stderr.write('Error: Could not find any OAT/ODEX files to process.\n')
    sys.exit(1)

  proguard_map = load_proguard_map(args.map) if args.map else None

  parsed_data = list(
      stream_and_parse_oatdump(
          image_files,
          proguard_map,
          is_host_file=is_host,
          art_image_output=args.art_image_output,
          art_image_only=args.art_image_only,
      )
  )

  if not parsed_data:
    print('No data found in oatdump. The report will be empty.')
  else:
    print(f'Generating pprof report to {args.output}...')
    generate_pprof_report(parsed_data, args.output, args.dex_file_oriented, sys.argv)
    print('Done.')
    print(f'Report saved to: {os.path.abspath(args.output)}')
    print(f'Tip: To upload to pprof web UI, run:')
    print(f'pprof -flame {os.path.abspath(args.output)}')


if __name__ == '__main__':
  main(sys.argv[1:])
