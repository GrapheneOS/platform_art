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

.class public interface abstract annotation LMyAnno;
.super Ljava/lang/Object;
.implements Ljava/lang/annotation/Annotation;

.annotation system Ldalvik/annotation/AnnotationDefault;
    value = .subannotation LMyAnno;
        booleanArray = {
            1
        }
        byteArray = {
            1
        }
        charArray = {
            1
        }
        shortArray = {
            1
        }
        intArray = {
            1.0f
        }
        intArray2 = {
            "string"
        }
        longArray = {
            1
        }
        floatArray = {
            1
        }
        doubleArray = {
            1
        }
        stringArray = {
            1
        }
        classArray = {
            1
        }
        objectArray = {
            1
        }
        objectArray2 = {
            .enum LStash;->OBJ:Ljava/lang/Object;
        }
    .end subannotation
.end annotation

.method public abstract booleanArray()[Z
.end method

.method public abstract byteArray()[B
.end method

.method public abstract charArray()[C
.end method

.method public abstract shortArray()[S
.end method

.method public abstract intArray()[I
.end method

.method public abstract intArray2()[I
.end method

.method public abstract longArray()[J
.end method

.method public abstract floatArray()[F
.end method

.method public abstract doubleArray()[D
.end method

.method public abstract stringArray()[Ljava/lang/String;
.end method

.method public abstract classArray()[Ljava/lang/Class;
.end method

.method public abstract objectArray()[LExpected;
.end method

.method public abstract objectArray2()[LExpected;
.end method
