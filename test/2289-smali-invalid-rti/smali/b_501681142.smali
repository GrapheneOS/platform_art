#
# Copyright (C) 2026 The Android Open Source Project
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

.class public LB501681142;
.super Ljava/lang/Object;

.method public static main()V
    .registers 4

    const/4 v0, 0x0
    # cast null to object
    move-object v1, v0

    :loop
    # always false
    if-gtz v0, :exit
    # v2 = v1[v0]
    aget-object v2, v1, v0
    # Triggered crash due to unresolved RTI for v2
    invoke-virtual {v2}, Ljava/lang/Object;->getClass()Ljava/lang/Class;
    check-cast v2, [Ljava/lang/Object;
    # v1 = v2
    move-object v1, v2
    goto :loop

    :exit
    return-void
.end method
