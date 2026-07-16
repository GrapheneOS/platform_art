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
        String name = System.getProperty("java.vm.name");
        if (!"Dalvik".equals(name)) {
            return;
        }
        testGetExecutableMethodFileOffsets();
    }

    private static void testGetExecutableMethodFileOffsets() throws Exception {
        Class<?> vmDebugClass = Class.forName("dalvik.system.VMDebug");
        Method getOffsetsMethod = vmDebugClass.getDeclaredMethod(
                "getExecutableMethodFileOffsets", Method.class);

        Method targetMethod = Main.class.getDeclaredMethod("main", String[].class);

        Object offsets = getOffsetsMethod.invoke(null, targetMethod);
        if (offsets != null) {
            throw new RuntimeException(
                "Expected null offsets when JIT compilation is disabled, but got: " + offsets);
        }
    }

}
