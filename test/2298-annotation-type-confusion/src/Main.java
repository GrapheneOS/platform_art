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
    public static void main(String[] args) {
        try {
            Class<?> annoClass = Class.forName("MyAnno");
            checkMethod(annoClass, "booleanArray");
            checkMethod(annoClass, "byteArray");
            checkMethod(annoClass, "charArray");
            checkMethod(annoClass, "shortArray");
            checkMethod(annoClass, "intArray");
            checkMethod(annoClass, "intArray2");
            checkMethod(annoClass, "longArray");
            checkMethod(annoClass, "floatArray");
            checkMethod(annoClass, "doubleArray");
            checkMethod(annoClass, "stringArray");
            checkMethod(annoClass, "classArray");
            checkMethod(annoClass, "objectArray");
            checkMethod(annoClass, "objectArray2");
        } catch (Throwable t) {
            throw new RuntimeException("Unexpected exception in main", t);
        }
    }

    private static void checkMethod(Class<?> annoClass, String name) {
        try {
            Method m = annoClass.getDeclaredMethod(name);
            Object val = m.getDefaultValue();
            throw new RuntimeException("Failed: " + name
                    + " did not throw ArrayStoreException");
        } catch (ArrayStoreException expected) {
            // Expected exception.
        } catch (Throwable t) {
            throw new RuntimeException("Unexpected exception for " + name, t);
        }
    }
}
