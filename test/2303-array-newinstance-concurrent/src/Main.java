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

import java.lang.reflect.Array;

public class Main {
    private static volatile boolean running = true;

    public static void main(String[] args) throws Exception {
        final int[] dimensions = new int[] { 1, 1 };

        // Thread to mutate dimensions array
        Thread mutator = new Thread(new Runnable() {
            @Override
            public void run() {
                while (running) {
                    dimensions[1] = -1;
                    dimensions[1] = 1;
                }
            }
        });
        mutator.start();

        try {
            // Run the allocation loop for some time
            long endTime = System.currentTimeMillis() + 2000; // Run for 2 seconds
            while (System.currentTimeMillis() < endTime) {
                try {
                    Object arr = Array.newInstance(byte.class, dimensions);
                    if (arr != null) {
                        Object[] arr2d = (Object[]) arr;
                        Object inner = arr2d[0];
                        if (inner != null) {
                            int len = Array.getLength(inner);
                            if (len < 0) {
                                throw new RuntimeException(
                                        "Corrupted array detected! Length: " + len);
                            }
                        }
                    }
                } catch (NegativeArraySizeException expected) {
                    // Expected occasionally when the negative value is caught by validation.
                }
            }
        } finally {
            running = false;
            mutator.join();
        }
    }
}
