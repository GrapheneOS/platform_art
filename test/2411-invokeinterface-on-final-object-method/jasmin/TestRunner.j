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

.class public TestRunner
.super java/lang/Object

.method public <init>()V
   aload_0
   invokespecial java/lang/Object/<init>()V
   return
.end method

.method public static runGetClass()Ljava/lang/Class;
   .limit stack 2
   .limit locals 1
   new TestClass
   dup
   invokespecial TestClass/<init>()V
   astore_0

   aload_0
   invokeinterface MyInterface/getClass()Ljava/lang/Class; 1
   areturn
.end method

.method public static runToString()Ljava/lang/String;
   .limit stack 2
   .limit locals 1
   new TestClass
   dup
   invokespecial TestClass/<init>()V
   astore_0

   aload_0
   invokeinterface MyInterface/toString()Ljava/lang/String; 1
   areturn
.end method

.method public static runNotify()V
   .limit stack 2
   .limit locals 1
   new TestClass
   dup
   invokespecial TestClass/<init>()V
   astore_0

   aload_0
   monitorenter
   aload_0
   invokeinterface MyInterface/notify()V 1
   aload_0
   monitorexit
   return
.end method

.method public static runHashCode()I
   .limit stack 2
   .limit locals 1
   new TestClass
   dup
   invokespecial TestClass/<init>()V
   astore_0

   aload_0
   invokeinterface MyInterface/hashCode()I 1
   ireturn
.end method
