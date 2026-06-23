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

import java.lang.invoke.MethodHandles;
import java.lang.invoke.VarHandle;

public class Main {
    static class Receiver {
        Double field = 1.0;
    }

    public static void main(String[] args) throws Throwable {
        VarHandle vh = MethodHandles.lookup().findVarHandle(
                Receiver.class, "field", Double.class);
        Receiver r = new Receiver();
        // This will perform:
        // 1. Copy r to accessor_frame[0]
        // 2. Box 2.0 to Double (allocates, triggers GC)
        // If accessor_frame is not visited by the GC, accessor_frame[0] (which is r)
        // becomes stale.
        vh.set(r, 2.0);
        if (r.field == null || !r.field.equals(2.0)) {
            throw new RuntimeException("Expected r.field to be 2.0, but got: " + r.field);
        }
    }
}
