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

import java.lang.invoke.MethodHandle;
import java.lang.invoke.MethodHandles;
import java.lang.invoke.MethodType;

class Super {
    public static boolean called = false;
    public final void foo() {
        called = true;
    }
}

class Sub extends Super {
    // Inherits foo()
}

public class Main {
    public static void main(String[] args) throws Throwable {
        Super s = new Sub();
        MethodHandle mh = MethodHandles.lookup().findVirtual(
            Super.class, "foo", MethodType.methodType(void.class));

        invokeTarget(mh, s);

        if (!Super.called) {
            throw new RuntimeException("Failed: foo was not called");
        }
    }

    public static void invokeTarget(MethodHandle mh, Super s) throws Throwable {
        mh.invokeExact(s);
    }
}
