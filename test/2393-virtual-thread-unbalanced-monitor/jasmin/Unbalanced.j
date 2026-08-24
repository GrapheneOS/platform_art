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

.class                   public Unbalanced
.super                   java/lang/Object
.implements              java/lang/Runnable

.field private final monitor Ljava/lang/Object;

.method public <init>(Ljava/lang/Object;)V
  .limit stack 2
  .limit locals 2
  aload_0
  invokespecial java/lang/Object/<init>()V
  aload_0
  aload_1
  putfield Unbalanced/monitor Ljava/lang/Object;
  return
.end method

.method public run()V
  .limit stack 1
  .limit locals 1
  aload_0
  getfield Unbalanced/monitor Ljava/lang/Object;
  monitorenter
  invokestatic Main/parkAndVerify()V
  return
.end method
