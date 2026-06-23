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

import java.lang.reflect.Method;

public class Main {
    public static void main(String[] args) throws Exception {
        Class<?> targetClass = Class.forName("Target");
        Class<?> callerClass = Class.forName("Caller");

        Object target = targetClass.getDeclaredConstructor().newInstance();

        Method testMethod = callerClass.getMethod("test", targetClass, Object.class);

        // Storing null is OK. Should not throw any exception.
        testMethod.invoke(null, target, null);

        // Storing non-null incompatible object should throw NoClassDefFoundError.
        Object incompatibleVal = new Object();
        try {
            testMethod.invoke(null, target, incompatibleVal);
            // If the bug is present, we will reach here.
            throw new Error("Expected NoClassDefFoundError but stored successfully.");
        } catch (java.lang.reflect.InvocationTargetException expected) {
            Throwable cause = expected.getCause();
            if (cause instanceof NoClassDefFoundError && cause.getMessage().contains("Widget")) {
                // Caught expected exception, do nothing.
            } else {
                throw new Error("Unexpected exception: " + cause, cause);
            }
        }
    }
}
