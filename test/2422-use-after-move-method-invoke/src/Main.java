/*
 * Copyright (C) 2026 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

public class Main {
    public static void main(String[] args) throws Throwable {
        Class<?> targetClass = Target.class;
        Object target = targetClass.newInstance();

        // Retrieve the Method object unchecked (bypasses eager reflection resolution). This can
        // also be achieved with JNI GetMethodID.
        java.lang.reflect.Method getDeclaredMethodsUnchecked =
            Class.class.getDeclaredMethod("getDeclaredMethodsUnchecked", boolean.class);
        java.lang.reflect.Method[] methods =
            (java.lang.reflect.Method[]) getDeclaredMethodsUnchecked.invoke(targetClass, false);

        java.lang.reflect.Method runMethod = null;
        for (java.lang.reflect.Method m : methods) {
            if (m.getName().equals("run")) {
                runMethod = m;
                break;
            }
        }
        if (runMethod == null) {
            throw new RuntimeException("Method run not found");
        }

        Target.expectedReceiver = target;

        // In gcstress mode, this will trigger GC during type resolution of
        // SecondParam inside the invoke.
        runMethod.invoke(target, (Object) null);

        if (!Target.targetInvoked) {
            throw new RuntimeException("Target method was not invoked");
        }

        if (Target.hasError) {
            throw new RuntimeException("Receiver mismatch due to moving GC");
        }
    }
}
