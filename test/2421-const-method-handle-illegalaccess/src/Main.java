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

import java.lang.reflect.InvocationTargetException;
import java.lang.reflect.Method;

public class Main {

    public static void main(String[] args) throws Throwable {
        Class clazz = Class.forName("InvokeDirect");
        Method m = clazz.getDeclaredMethod("get");
        try {
            m.invoke(null);
            throw new AssertionError("unreachable");
        } catch (InvocationTargetException ite) {
            if (!(ite.getCause() instanceof IllegalAccessError)) {
                throw new AssertionError("IllegalAccessError was expected", ite.getCause());
            }
        }
    }
}
