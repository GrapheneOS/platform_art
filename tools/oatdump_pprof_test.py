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

import gzip
import os
import sys
import tempfile
import unittest
import oatdump_pprof

try:
  import profile_pb2
except ImportError:
  # Allow running the script from a checkout, not as a python_binary_host
  ANDROID_BUILD_TOP = os.environ.get('ANDROID_BUILD_TOP')
  sys.path.append(ANDROID_BUILD_TOP + '/system/extras/simpleperf/scripts')
  import profile_pb2


class OatdumpPprofTest(unittest.TestCase):

  def test_oatdump_pprof_smoke(self):
    with tempfile.TemporaryDirectory() as temp_dir:
      oatdump_file_path = os.path.join(temp_dir, 'oatdump.txt')
      map_file_path = os.path.join(temp_dir, 'proguard.map')
      output_file_path = os.path.join(temp_dir, 'output.pprof')

      with open(oatdump_file_path, 'w') as f:
        f.write("""
OatDexFile:
location: /system_ext/priv-app/SystemUIGoogle/SystemUIGoogle.apk!classes2.dex
1: Landroid/app/Activity; (2 methods)
  1: void android.app.Activity.<init>() (dex_method_idx=0)
    CODE: (offset=0x00001234 size=64)
  2: void android.app.Activity.onCreate(android.os.Bundle) (dex_method_idx=1)
    CODE: (offset=0x00005678 size=128)
a: La; (1 method)
  1: void a.a() (dex_method_idx=3)
    CODE: (offset=0x0000def0 size=256)
""")

      with open(map_file_path, 'w') as f:
        f.write("""com.example.MyClass -> a:
    void myMethod() -> a
""")

      oatdump_pprof.main([
          '--oatdump-file',
          oatdump_file_path,
          '--map',
          map_file_path,
          '--output',
          output_file_path,
      ])

      self.assertTrue(os.path.exists(output_file_path))
      self.assertGreater(os.path.getsize(output_file_path), 0)

      with gzip.open(output_file_path, 'rb') as f:
        profile = profile_pb2.Profile()
        profile.ParseFromString(f.read())
        string_table = profile.string_table
        self.assertIn(os.path.basename(oatdump_file_path), string_table)
        self.assertIn('android', string_table)
        self.assertIn('android.app', string_table)
        self.assertIn('android.app.Activity', string_table)
        self.assertIn(
            'android.app.Activity.onCreate(android.os.Bundle)', string_table
        )
        self.assertIn('com.example.MyClass', string_table)
        self.assertIn('com.example.MyClass.myMethod()', string_table)
        self.assertNotIn('a', string_table)
        self.assertNotIn('a()', string_table)
        self.assertNotIn('a.a()', string_table)

  def test_oatdump_pprof_art_image(self):
    with tempfile.TemporaryDirectory() as temp_dir:
      oatdump_file_path = os.path.join(temp_dir, 'base.odex')
      map_file_path = os.path.join(temp_dir, 'proguard.map')
      output_file_path = os.path.join(temp_dir, 'output.pprof')

      # Write a combined dump (ART STATS + OAT)
      with open(oatdump_file_path, 'w') as f:
        f.write("""
IMAGE LOCATION: /system/framework/boot.art

OBJECTS:
0x12345678: java.lang.String
  ...
0x98765432: a
  0x50000000: java.lang.Class "java.lang.String" (Initialized)
    classSize: 1000
  0x50000020: java.lang.Class "a" (Initialized)
    classSize: 2000

  0x1000: 0x00100000   ArtMethod: void java.lang.String.getBytes()
  0x1004: 0x00100020   ArtMethod: void a.myMethod()

STATS:
ArtFile   1     60.000KB 100.0%
  Header                                               1      1.000KB   1.7%
  Objects                                              1     50.000KB  83.3%
  ArtFields                                            1      4.000KB   6.7%
  ArtMethods                                           1      5.000KB   8.3%
Objects   3     50.000KB 100.0%
  Ljava/lang/Class;                                    2      10.000KB  20.0%
  Ljava/lang/String;                                   10     30.000KB  60.0%
  La;                                                  5      10.000KB  20.0%
OatFile   1    100.000KB 100.0%
  ...

OAT LOCATION: /system/framework/boot.oat
OatDexFile:
location: /system/framework/boot.jar!classes.dex
1: Landroid/app/Activity; (1 method)
  1: void android.app.Activity.onCreate(android.os.Bundle) (dex_method_idx=1)
    CODE: (offset=0x00005678 size=128)
""")

      with open(map_file_path, 'w') as f:
        f.write("""com.example.MyClass -> a:
    void myMethod() -> myMethod
""")

      # Test 1: --art-image-output=summary (Default: non-detailed)
      oatdump_pprof.main([
          '--oatdump-file',
          oatdump_file_path,
          '--map',
          map_file_path,
          '--output',
          output_file_path,
          '--art-image-output',
          'summary',
      ])

      self.assertTrue(os.path.exists(output_file_path))
      with gzip.open(output_file_path, 'rb') as f:
        profile = profile_pb2.Profile()
        profile.ParseFromString(f.read())
        string_table = profile.string_table

        # Verify OAT data is present
        self.assertIn(
            'android.app.Activity.onCreate(android.os.Bundle)', string_table
        )

        # Verify ART sections are present (including ArtMethods as a section)
        self.assertIn('Sections', string_table)
        self.assertIn('Sections.ArtFields', string_table)
        self.assertIn('Sections.ArtMethods', string_table)

        # Verify ART methods details are NOT present
        self.assertNotIn('java.lang.String.[method-metadata]', string_table)

        # Verify ART objects are present (including java.lang.Class)
        self.assertIn('java.lang.String.[instances]', string_table)
        self.assertIn('java.lang.Class.[instances]', string_table)
        self.assertNotIn('java.lang.String.[class-object]', string_table)

      # Test 2: --art-image-output=full
      oatdump_pprof.main([
          '--oatdump-file',
          oatdump_file_path,
          '--map',
          map_file_path,
          '--output',
          output_file_path,
          '--art-image-output',
          'full',
      ])

      self.assertTrue(os.path.exists(output_file_path))
      with gzip.open(output_file_path, 'rb') as f:
        profile = profile_pb2.Profile()
        profile.ParseFromString(f.read())
        string_table = profile.string_table

        # Verify OAT data is present
        self.assertIn(
            'android.app.Activity.onCreate(android.os.Bundle)', string_table
        )

        # Verify ART sections are present (except ArtMethods which is detailed)
        self.assertIn('Sections', string_table)
        self.assertIn('Sections.ArtFields', string_table)
        self.assertNotIn('Sections.ArtMethods', string_table)

        # Verify ART methods details are present
        self.assertIn('java.lang.String.[method-metadata].getBytes()', string_table)
        self.assertIn('com.example.MyClass.[method-metadata].myMethod()', string_table)

        # Verify ART objects are present (java.lang.Class should be absent from Objects)
        self.assertIn('java.lang.String.[instances]', string_table)
        self.assertNotIn('java.lang.Class.[instances]', string_table)

        # Verify ClassObjects are present and deobfuscated
        self.assertIn('java.lang.String.[class-object]', string_table)
        self.assertIn('com.example.MyClass.[class-object]', string_table)

      # Test 3: --art-image-output=full --art-image-only
      oatdump_pprof.main([
          '--oatdump-file',
          oatdump_file_path,
          '--map',
          map_file_path,
          '--output',
          output_file_path,
          '--art-image-output',
          'full',
          '--art-image-only',
      ])

      self.assertTrue(os.path.exists(output_file_path))
      with gzip.open(output_file_path, 'rb') as f:
        profile = profile_pb2.Profile()
        profile.ParseFromString(f.read())
        string_table = profile.string_table

        # Verify OAT data is NOT present
        self.assertNotIn(
            'android.app.Activity.onCreate(android.os.Bundle)', string_table
        )

        # Verify ART sections, objects, methods, and class objects are still present
        self.assertIn('Sections', string_table)
        self.assertIn('java.lang.String.[instances]', string_table)
        self.assertIn('java.lang.String.[method-metadata].getBytes()', string_table)
        self.assertIn('java.lang.String.[class-object]', string_table)

        # Verify only ART mapping is present
        mappings = [string_table[m.filename] for m in profile.mapping]
        self.assertNotIn(oatdump_file_path, mappings)
        self.assertIn(oatdump_file_path.replace('.odex', '.art'), mappings)

      # Test 4: --art-image-only (should default to full)
      oatdump_pprof.main([
          '--oatdump-file',
          oatdump_file_path,
          '--map',
          map_file_path,
          '--output',
          output_file_path,
          '--art-image-only',
      ])

      self.assertTrue(os.path.exists(output_file_path))
      with gzip.open(output_file_path, 'rb') as f:
        profile = profile_pb2.Profile()
        profile.ParseFromString(f.read())
        string_table = profile.string_table

        # Verify OAT data is NOT present
        self.assertNotIn(
            'android.app.Activity.onCreate(android.os.Bundle)', string_table
        )

        # Verify ART sections, objects, methods, and class objects are still present (because it defaulted to full)
        self.assertIn('Sections', string_table)
        self.assertIn('java.lang.String.[instances]', string_table)
        self.assertIn('java.lang.String.[method-metadata].getBytes()', string_table)
        self.assertIn('java.lang.String.[class-object]', string_table)


if __name__ == '__main__':
  unittest.main()
