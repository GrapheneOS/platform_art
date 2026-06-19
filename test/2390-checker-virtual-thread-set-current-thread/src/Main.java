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

/**
 * Test Thread.setCurrentThread(Thread) and Thread.currentThread() GVN optimization.
 * When Thread.setCurrentThread(Thread) is called between 2 Thread.currentThread() calls,
 * the 2 calls shouldn't be optimized away by the Global Value Numbering feature
 * in the compiler.
 */
public class Main {
    public static void main(String[] args) throws Exception {
        if (!com.android.art.flags.Flags.virtualThreadImplV1()) {
            return;
        }
        $noinline$testCurrentThreadNotDeduplicated();
    }

    /// CHECK-START: void Main.$noinline$testCurrentThreadNotDeduplicated() GVN (before)
    /// CHECK: InvokeStaticOrDirect method_name:java.lang.Thread.currentThread
    /// CHECK: InvokeStaticOrDirect method_name:java.lang.Thread.currentThread

    /// CHECK-START: void Main.$noinline$testCurrentThreadNotDeduplicated() GVN (after)
    /// CHECK: InvokeStaticOrDirect method_name:java.lang.Thread.currentThread
    /// CHECK: InvokeStaticOrDirect method_name:java.lang.Thread.currentThread
    private static void $noinline$testCurrentThreadNotDeduplicated() throws Exception {
        Thread t1 = Thread.currentThread();
        Thread newThread = Thread.ofVirtual().unstarted(Main::emptyTask);

        setCurrentThread(t1, newThread);
        Thread t2 = Thread.currentThread();

        // Restore to avoid side effects on JVM/runner
        setCurrentThread(t1, t1);

        if (t2 != newThread) {
            throw new AssertionError("Expected t2 to be newThread, but got: " + t2);
        }
    }

    private static void emptyTask() {
        // Empty task
    }

    // Use reflection to call the package-private method Thread.setCurrentThread(Thread).
    private static void setCurrentThread(Thread t, Thread newCurrent) throws Exception {
        Method m =
                Thread.class.getDeclaredMethod("setCurrentThread", Thread.class);
        m.setAccessible(true);
        m.invoke(t, newCurrent);
    }
}
