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

.class public LTestRunner;
.super Ljava/lang/Object;

.method public constructor <init>()V
    .locals 0
    invoke-direct {p0}, Ljava/lang/Object;-><init>()V
    return-void
.end method

.method public static runGetClassRange(LMyInterface;)Ljava/lang/Class;
    .locals 2
    invoke-interface/range {p0 .. p0}, LMyInterface;->getClass()Ljava/lang/Class;
    move-result-object v0
    return-object v0
.end method

.method public static runToStringRange(LMyInterface;)Ljava/lang/String;
    .locals 2
    invoke-interface/range {p0 .. p0}, LMyInterface;->toString()Ljava/lang/String;
    move-result-object v0
    return-object v0
.end method
