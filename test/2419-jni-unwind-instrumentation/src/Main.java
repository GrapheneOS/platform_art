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
    public static void main(String[] args) throws Exception {
        System.loadLibrary(args[0]);
        try {
            // Call native JNI method that will dynamically deoptimize itself,
            // overwriting its entrypoint to Generic JNI stub.
            // The active JNI stub frame (compiled JNI stub) must be unwound correctly.
            nativeWaitAndThrow();
            throw new Error("Failed: nativeWaitAndThrow returned without throwing.");
        } catch (RuntimeException e) {
            if (!"JNI Unwind Success".equals(e.getMessage())) {
                System.out.println("Unexpected exception message: " + e.getMessage());
                e.printStackTrace();
            }
        }
    }

    private static native void deoptimizeNativeMethod(Class<?> cls, String methodName);

    private static native void nativeWaitAndThrow();

    public static void startDeopt() {
        deoptimizeNativeMethod(Main.class, "nativeWaitAndThrow");
    }

}
