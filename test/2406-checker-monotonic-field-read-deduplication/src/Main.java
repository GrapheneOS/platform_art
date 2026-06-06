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

public class Main {

    public static void main(String[] args) throws Exception {
        int value = 1000;
        assertEquals(2000, $noinline$calculate(new Record1(value)));
        assertEquals(2000, $noinline$calculate(value));
        assertEquals(2000, $noinline$calculate(new Holder(value)));
        assertEquals(3, $noinline$recordConstructor(1, 2));
    }

    /// CHECK-START: int Main.$noinline$calculate(Main$Record1) GVN (before)
    /// CHECK:                      InstanceFieldGet field_name:Main$Record1.f1
    /// CHECK:                      InvokeStaticOrDirect
    /// CHECK:                      InstanceFieldGet field_name:Main$Record1.f1

    /// CHECK-START: int Main.$noinline$calculate(Main$Record1) GVN (after)
    /// CHECK:                      InstanceFieldGet field_name:Main$Record1.f1
    /// CHECK:                      InvokeStaticOrDirect
    /// CHECK:                      InstanceFieldGet field_name:Main$Record1.f1
    private static int $noinline$calculate(Record1 r) {
        int sum = r.f1;
        $noinline$effectful();
        return sum += r.f1;
    }

    /// CHECK-START: int Main.$noinline$calculate(java.lang.Integer) GVN (before)
    /// CHECK:                      InstanceFieldGet field_name:java.lang.Integer.value
    /// CHECK:                      InvokeStaticOrDirect
    /// CHECK:                      InstanceFieldGet field_name:java.lang.Integer.value

    /// CHECK-START: int Main.$noinline$calculate(java.lang.Integer) GVN (after)
    /// CHECK: <<Value:i\d+>>       InstanceFieldGet field_name:java.lang.Integer.value
    /// CHECK:                      InvokeStaticOrDirect
    /// CHECK-NOT:                  InstanceFieldGet field_name:java.lang.Integer.value
    /// CHECK:                      Add [<<Value>>,<<Value>>]
    private static int $noinline$calculate(Integer i) {
        int sum = i.intValue();
        $noinline$effectful();
        return sum += i.intValue();
    }

    /// CHECK-START: int Main.$noinline$calculate(Main$Holder) GVN (before)
    /// CHECK:                      InstanceFieldGet field_name:Main$Holder.f1
    /// CHECK:                      InvokeStaticOrDirect
    /// CHECK:                      InstanceFieldGet field_name:Main$Holder.f1

    /// CHECK-START: int Main.$noinline$calculate(Main$Holder) GVN (after)
    /// CHECK:                      InstanceFieldGet field_name:Main$Holder.f1
    /// CHECK:                      InvokeStaticOrDirect
    /// CHECK:                      InstanceFieldGet field_name:Main$Holder.f1
    private static int $noinline$calculate(Holder h) {
        int sum = h.f1;
        $noinline$effectful();
        return sum += h.f1;
    }

    private static int $noinline$recordConstructor(int f1, int f2) {
        Record2 record2 = new Record2(f1, f2);
        return record2.f2();
    }

    record Record1(int f1) {
        public Record1 twice() {
            return new Record1(2 * f1);
        }
    }
    record Record2(int f1, int f2) {
        public Record2(int f1, int f2) {
            // A future javac might not compile this.
            int uninitialized = f1();
            this.f1 = f1 + uninitialized;
            this.f2 = f2 + this.f1;
        }
    }

    private static final class Holder {
        final int f1;
        Holder(int f1) {
            this.f1 = f1;
        }
    }

    private static void $noinline$effectful() {}

    private static void assertEquals(int expected, int actual) {
        if (expected != actual) {
            throw new AssertionError("Expected: " + expected + ", got: " + actual);
        }
    }
}
