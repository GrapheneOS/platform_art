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

    static final Object LOCK = Integer.valueOf(1000);
    static final Integer INT_LOCK = Integer.valueOf(1000);
    static Object NULLABLE_LOCK = Integer.valueOf(1000);
    static Integer NULLABLE_INT_LOCK = Integer.valueOf(1000);
    static int counter = 0;
    public static void main(String[] args) {
        System.loadLibrary(args[0]);
        if (!valueClassesEnabled()) {
            return;
        }

        throwsIdentityException(() -> {
            synchronized (INT_LOCK) {
                counter++;
            }
        });

        throwsIdentityException(() -> {
            synchronized (LOCK) {
                counter++;
            }
        });

        throwsIdentityException(() -> {
            synchronized (NULLABLE_INT_LOCK) {
                counter++;
            }
        });

        throwsIdentityException(() -> {
            synchronized (NULLABLE_LOCK) {
                counter++;
            }
        });

        throwsIdentityException(() -> monitorEnter(LOCK));
        throwsIdentityException(() -> monitorExit(LOCK));
        throwsIdentityException(() -> new Unbalanced().unbalanced(LOCK));
    }

    private static void throwsIdentityException(Runnable r) {
        try {
            r.run();
            throw new Error("Unreachable!");
        } catch (Exception exception) {
            // TODO(b/488315413): test is listed in knownfailures.json, but it is still being
            // compiled.
            if (!exception.getClass().getName().equals("java.lang.IdentityException")) {
                throw new AssertionError("Unexpected exception: ", exception);
            }
        }
    }

    private static native boolean valueClassesEnabled();
    private static native void monitorEnter(Object obj);
    private static native void monitorExit(Object obj);
}
