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

import java.lang.reflect.Constructor;
import java.lang.reflect.InvocationHandler;
import java.lang.reflect.Method;
import java.lang.reflect.Proxy;
import java.util.concurrent.atomic.AtomicBoolean;

public class Main {
    // An interface with two methods. We will only implement one of them in the proxy
    // to force the class linker to create a copied (miranda) method for the other,
    // which triggers ReallocMethods.
    interface MyInterface {
        void implementedMethod();
        void unimplementedMethod();
    }

    private static Method generateProxyM;
    private static Class<?>[] interfaces;
    private static ClassLoader loader;
    private static Method[] methods;
    private static Class<?>[][] exceptions;

    public static void main(String[] args) {
        try {
            // We bypass the Java-side java.lang.reflect.Proxy cache and validation
            // by calling the native generateProxy method directly via reflection.
            // This allows us to pass an incomplete list of methods to implement.
            generateProxyM = Proxy.class.getDeclaredMethod(
                    "generateProxy",
                    String.class,
                    Class[].class,
                    ClassLoader.class,
                    Method[].class,
                    Class[][].class);
            generateProxyM.setAccessible(true);

            interfaces = new Class<?>[]{MyInterface.class};
            loader = MyInterface.class.getClassLoader();
            // We only pass implementedMethod. unimplementedMethod is left out.
            methods = new Method[] { MyInterface.class.getMethod("implementedMethod") };
            exceptions = new Class<?>[1][0];

            // To trigger the crash, we need the methods array to move during
            // reallocation in LinearAlloc. A single-threaded test would always resize
            // in-place. By running multiple threads concurrently, we force interleaving
            // allocations in the shared LinearAlloc arena, which forces the array to move.
            int numThreads = 8;
            Thread[] threads = new Thread[numThreads];
            final AtomicBoolean failed = new AtomicBoolean(false);

            for (int t = 0; t < numThreads; ++t) {
                final int threadId = t;
                threads[t] = new Thread(new Runnable() {
                    public void run() {
                        try {
                            for (int i = 0; i < 100; ++i) {
                                // Use unique names to avoid duplicate class definition errors
                                // in the same classloader.
                                String name = "$Proxy_" + threadId + "_" + i;
                                Class<?> proxyClass = (Class<?>) generateProxyM.invoke(
                                        null, name, interfaces, loader, methods, exceptions);
                                // Instantiate and invoke the implemented method to ensure
                                // the class is fully linked and usable. If the bug is present,
                                // this would crash (or we would crash during GC/linking).
                                InvocationHandler handler = new InvocationHandler() {
                                    public Object invoke(Object proxy,
                                                         Method method,
                                                         Object[] args) {
                                        return null;
                                    }
                                };
                                Constructor<?> cons = proxyClass.getConstructor(
                                        InvocationHandler.class);
                                Object proxyInstance = cons.newInstance(handler);
                                Method implM = proxyClass.getMethod("implementedMethod");
                                implM.invoke(proxyInstance);
                            }
                        } catch (Exception e) {
                            System.err.println("Thread " + threadId + " failed");
                            e.printStackTrace();
                            failed.set(true);
                        }
                    }
                });
            }

            for (Thread t : threads) {
                t.start();
            }

            for (Thread t : threads) {
                t.join();
            }

            if (failed.get()) {
                throw new RuntimeException("Test FAILED");
            }

        } catch (Exception e) {
            throw new RuntimeException(e);
        }
    }
}
