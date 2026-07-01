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

import java.time.Instant;
import java.time.Year;
import java.util.Optional;

public class Main {

    public static void main(String[] args) {
        System.loadLibrary(args[0]);
        if (!valueClassesEnabled()) {
            return;
        }

        Object obj = new Object();

        // Large enough to not be in the Integer.cache.
        int value = 1_000_000;
        $noinline$assertEquals($noinline$valueOf(value), $noinline$valueOf(value));
        $noinline$assertNotEquals($noinline$valueOf(value), $noinline$valueOf(value + 1));
        $noinline$assertNotEquals($noinline$valueOf(value), null);
        $noinline$assertNotEquals(null, $noinline$valueOf(value));
        $noinline$assertNotEquals($noinline$valueOf(value), Year.of(value));
        $noinline$assertEquals(obj, obj);
        $noinline$assertEquals(null, null);
        $noinline$assertNotEquals(new Object(), new Object());

        Float firstNan = Float.intBitsToFloat(0x7ff80000);
        Float secondNan = Float.intBitsToFloat(0x7ff80001);

        $noinline$assertNotEquals(firstNan, secondNan);
        $noinline$assertNotEquals(Optional.of(firstNan), Optional.of(secondNan));
        $noinline$assertEquals(Optional.of(firstNan), Optional.of(firstNan));

        $noinline$assertEquals(Optional.of($noinline$valueOf(value)),
            Optional.of($noinline$valueOf(value)));
        $noinline$assertNotEquals(Optional.of($noinline$valueOf(value)),
            Optional.of($noinline$valueOf(value + 1)));
        $noinline$assertEquals(Optional.empty(), Optional.empty());
        $noinline$assertNotEquals(Optional.empty(), Optional.of("value"));
        $noinline$assertNotEquals(Optional.of("value"), Optional.empty());

        Instant instant = Instant.ofEpochMilli(Long.MAX_VALUE);
        $noinline$assertEquals(instant, instant);
        $noinline$assertNotEquals(Instant.now(), instant);

        $noinline$assertNotEquals(Optional.of($noinline$valueOf(value)),
            Optional.of(Year.of(value)));

        $noinline$assertEquals(deepOptional(null), deepOptional(null));
        $noinline$assertEquals(deepOptional($noinline$valueOf(value)),
            deepOptional($noinline$valueOf(value)));
        $noinline$assertNotEquals(deepOptional($noinline$valueOf(value)),
            deepOptional($noinline$valueOf(value + 1)));

        // Using identical objects.
        Integer boxedInteger = $noinline$valueOf(value);
        $noinline$assertEquals(boxedInteger, boxedInteger);
        $noinline$assertEquals(Optional.of(boxedInteger), Optional.of(boxedInteger));
    }

    private static Integer $noinline$valueOf(int value) {
        return Integer.valueOf(value);
    }

    private static Optional deepOptional(Object seed) {
        Optional optional = Optional.ofNullable(seed);
        // Enough for recursive approach to run out of stack.
        for (int i = 0; i < 200_000; ++i) {
            optional = Optional.of(optional);
        }
        return optional;
    }

    private static void $noinline$assertEquals(Object a, Object b) {
        if ($noinline$notEquals(a, b)) {
            String msg =
                String.format("a (%s[%s]) != b (%s[%s])", a.getClass(), a, b.getClass(), b);
            throw new AssertionError(msg);
        }
        if (!$noinline$equals(a, b)) {
            String msg =
                String.format("a (%s[%s]) == b (%s[%s])", a.getClass(), a, b.getClass(), b);
            throw new AssertionError(msg);
        }
    }

    private static void $noinline$assertNotEquals(Object a, Object b) {
        if ($noinline$equals(a, b)) {
            String msg =
                String.format("a (%s[%s]) == b (%s[%s])", a.getClass(), a, b.getClass(), b);
            throw new AssertionError(msg);
        }
        if (!$noinline$notEquals(a, b)) {
            String msg =
                String.format("a (%s[%s]) != b (%s[%s])", a.getClass(), a, b.getClass(), b);
            throw new AssertionError(msg);
        }
    }

    private static boolean $noinline$equals(Object a, Object b) {
        return a == b;
    }

    private static boolean $noinline$notEquals(Object a, Object b) {
        return a != b;
    }

    private static native boolean valueClassesEnabled();
}
