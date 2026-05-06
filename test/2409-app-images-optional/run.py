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

import default_run

def run(ctx, args):
    # Run 1: Generate optional app image and run with it (image loaded, AOT code used).
    default_run.default_run(
        ctx,
        args,
        profile=True,
        test_args=["--optional-image-loaded"],
        Xcompiler_option=["--app-image-optional", "--initialize-app-image-classes=true"]
    )

    # Run 2: Generate optional app image, but force fallback (image NOT loaded, AOT code used).
    default_run.default_run(
        ctx,
        args,
        profile=True,
        app_image_missing_at_runtime=True,
        test_args=["--optional-image-missing"],
        Xcompiler_option=["--app-image-optional", "--initialize-app-image-classes=true"]
    )

    # Run 3: Generate required app image, but force fallback (image NOT loaded, AOT code NOT used).
    default_run.default_run(
        ctx,
        args,
        profile=True,
        app_image_missing_at_runtime=True,
        test_args=["--required-image-missing"],
        Xcompiler_option=["--initialize-app-image-classes=true"]
    )
