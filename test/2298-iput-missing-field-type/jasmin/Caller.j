; Copyright (C) 2026 The Android Open Source Project
;
; Licensed under the Apache License, Version 2.0 (the "License");
; you may not use this file except in compliance with the License.
; You may obtain a copy of the License at
;
;      http://www.apache.org/licenses/LICENSE-2.0
;
; Unless required by applicable law or agreed to in writing, software
; distributed under the License is distributed on an "AS IS" BASIS,
; WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
; See the License for the specific language governing permissions and
; limitations under the License.

.class public Caller
.super java/lang/Object

.method public <init>()V
   aload_0
   invokespecial java/lang/Object/<init>()V
   return
.end method

.method public static test(LTarget;Ljava/lang/Object;)V
   .limit stack 2
   .limit locals 2
   aload_0
   aload_1
   putfield Target/iwidget LWidget;
   return
.end method

.method public static getFieldAsObject(LTarget;)Ljava/lang/Object;
   .limit stack 2
   .limit locals 1
   aload_0
   getfield Target/iwidget LWidget;
   areturn
.end method
