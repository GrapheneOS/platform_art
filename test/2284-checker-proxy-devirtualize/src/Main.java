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

import java.lang.reflect.InvocationHandler;
import java.lang.reflect.Method;
import java.lang.reflect.Proxy;

interface MyInterface {
    void foo();
}

public class Main {
    public static final MyInterface PROXY =
            (MyInterface) Proxy.newProxyInstance(MyInterface.class.getClassLoader(),
                    new Class[] {MyInterface.class}, new InvocationHandler() {
                        @Override
                        public Object invoke(Object proxy, Method method, Object[] args) {
                            return null;
                        }
                    });

    private static native void ensureJitCompiled(Class<?> cls, String methodName);
    private static native boolean hasJitCompiledCode(Class<?> cls, String methodName);
    private static native boolean hasJit();

    public static void main(String[] args) throws Exception {
        System.loadLibrary(args[0]);

        // Force JIT compilation of the method
        ensureJitCompiled(Main.class, "$noinline$callInterface");

        if (hasJit() && !hasJitCompiledCode(Main.class, "$noinline$callInterface")) {
            throw new Error("Method was not JIT compiled!");
        }

        // Run the JITted method
        $noinline$callInterface();
    }

    /// CHECK-START: void Main.$noinline$callInterface() inliner (after)
    /// CHECK:     InvokeInterface method_name:MyInterface.foo
    public static void $noinline$callInterface() {
        PROXY.foo();
    }
}
