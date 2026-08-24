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

import android.system.Os;

import dalvik.system.VirtualThreadContext;

/**
 * Verify that a virtual thread isn't pinned on a carrier thread when parking with
 * an unbalanced monitor lock.
 */
public class Main {

    private static final Object MONITOR = new Object();

    public static void main(String[] args) throws InterruptedException {
        if (!com.android.art.flags.Flags.virtualThreadImplV1()) {
            return;
        }
        // Exit if the thread throws any unexpected exception.
        Thread.setDefaultUncaughtExceptionHandler((t, e) -> {
            System.err.println("thread: " + t.getName());
            e.printStackTrace(System.err);
            System.exit(1);
        });

        VirtualThreadContext context = startVirtualThreadAndVerifyNoPinning();
        Thread carrier2 = Thread.unparkVirtual(context);
        carrier2.join();
    }

    private static VirtualThreadContext startVirtualThreadAndVerifyNoPinning()
            throws InterruptedException {
        VirtualThreadContext context = startVirtualThreadAndGetParkedContext();
        if (context.parkedStates == null) {
            throw new AssertionError("virtual thread should be unmounted");
        }
        return context;
    }

    private static VirtualThreadContext startVirtualThreadAndGetParkedContext()
            throws InterruptedException {
        Thread carrier = Thread.startVirtual(() -> {
            try {
                new Unbalanced(MONITOR).run();
                // TODO(b/552399085): Throw IllegalMonitorStateException for an unbalanced lock.
                // throw new AssertionError("Should throw IllegalMonitorStateException");
            } catch (IllegalMonitorStateException e) {}
        });
        VirtualThreadContext context = carrier.getVirtualThreadContext();
        carrier.join();
        return context;
    }

    public static void parkAndVerify() {
        int tid1 = Os.gettid();
        long threadId1 = $noinline$getCarrierThreadId();
        if (!Thread.holdsLock(MONITOR)) {
            throw new AssertionError("Lock should be held before park");
        }
        Thread.parkVirtual();

        int tid2 = Os.gettid();
        long threadId2 = $noinline$getCarrierThreadId();
        if (!Thread.holdsLock(MONITOR)) {
            throw new AssertionError("Lock should be held after park");
        }

        // Verify that the 2 carrier threads are not the same.
        if (tid1 == tid2) {
            throw new AssertionError("tid shouldn't be the same: "
                    + tid1 + " != " + tid2);
        }
        if (threadId1 == threadId2) {
            throw new AssertionError("threadId shouldn't be the same: "
                    + threadId1 + " != " + threadId2);
        }
    }

    /**
     * This method is extracted to avoid holding a reference to the carrier thread.
     */
    private static long $noinline$getCarrierThreadId() {
        return Thread.currentThread().threadId();
    }
}
