#!/usr/bin/env python3
#
# Copyright (C) 2026 The Android Open Source Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.
#

import argparse
import zipfile

def main():
    parser = argparse.ArgumentParser(description="Build ART release for GMaven")
    parser.add_argument("--art-release-zip", required=True, help="Path to ART release zip")
    parser.add_argument("--art-version", required=True, help="ART version")
    parser.add_argument("--output", required=True, help="Path to the output file")

    args = parser.parse_args()

    pom_content = f"""
<project xmlns="http://maven.apache.org/POM/4.0.0" xmlns:xsi="http://www.w3.org/2001/XMLSchema-instance"
  xsi:schemaLocation="http://maven.apache.org/POM/4.0.0 https://maven.apache.org/xsd/maven-4.0.0.xsd">
  <modelVersion>4.0.0</modelVersion>

  <groupId>com.android.art</groupId>
  <artifactId>art</artifactId>
  <version>{args.art_version}</version>
  <packaging>zip</packaging>

  <licenses>
    <license>
      <name>Apache-2.0</name>
      <url>https://www.apache.org/licenses/LICENSE-2.0.txt</url>
      <distribution>repo</distribution>
    </license>
  </licenses>
</project>
"""

    with zipfile.ZipFile(args.output, "w") as zf:
        zf.write(args.art_release_zip, f"art-{args.art_version}.zip")
        zf.writestr(f"art-{args.art_version}.pom", pom_content.strip())

if __name__ == "__main__":
    main()
