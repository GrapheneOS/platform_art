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
import java.time.Instant;
import java.time.Year;
import java.util.Collections;
import java.util.Optional;
import java.util.concurrent.ThreadLocalRandom;

public class Main {

    record Record2(Object o1, Object o2) {}
    record Record3(Object o1, Object o2, Object o3) {}
    record Point(long re, long im) {}
    record JumboRecord(
        Object o1,
        Object o2,
        Object o3,
        Object o4,
        Object o5,
        Object o6,
        Object o7,
        Object o8,
        Object o9,
        Object o10,
        Object o11,
        Object o12,
        Object o13,
        Object o14,
        Object o15,
        Object o16,
        Object o17,
        Object o18,
        Object o19,
        Object o20,
        Object o21,
        Object o22,
        Object o23,
        Object o24,
        Object o25,
        Object o26,
        Object o27,
        Object o28,
        Object o29,
        Object o30,
        Object o31,
        Object o32,
        Object o33,
        Object o34,
        Object o35,
        Object o36,
        Object o37,
        Object o38,
        Object o39,
        Object o40,
        Object o41,
        Object o42) {}

    public static void main(String[] args) throws Exception {
        System.loadLibrary(args[0]);
        if (!valueClassesEnabled()) {
            return;
        }
        markAsValue(Record2.class);
        markAsValue(Record3.class);
        markAsValue(Point.class);
        markAsValue(JumboRecord.class);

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

        testTwoFields();
        testThreeFields();
        testPoint();
        testJumbo();
    }

    private static void testTwoFields() {
        int value = 1_000_000;
        $noinline$assertEquals(
            $noinline$twoFields($noinline$valueOf(value), $noinline$valueOf(value + 1)),
            $noinline$twoFields($noinline$valueOf(value), $noinline$valueOf(value + 1)));
        $noinline$assertNotEquals(
            $noinline$twoFields($noinline$valueOf(value + 1), $noinline$valueOf(value)),
            $noinline$twoFields($noinline$valueOf(value), $noinline$valueOf(value + 1)));
        $noinline$assertNotEquals(
            $noinline$twoFields($noinline$valueOf(value), new Object()),
            $noinline$twoFields($noinline$valueOf(value), new Object()));

        Object obj = new Object();
        $noinline$assertEquals($noinline$twoFields(obj, obj), $noinline$twoFields(obj, obj));
    }

    private static void testThreeFields() {
        int value = 1_000_000;
        $noinline$assertEquals(
            $noinline$threeFields($noinline$valueOf(value),
                $noinline$valueOf(value), $noinline$valueOf(value)),
            $noinline$threeFields($noinline$valueOf(value),
                $noinline$valueOf(value), $noinline$valueOf(value)));
        $noinline$assertNotEquals(
            $noinline$threeFields($noinline$valueOf(value),
                $noinline$valueOf(value), $noinline$valueOf(value)),
            $noinline$threeFields($noinline$valueOf(value + 1),
                $noinline$valueOf(value), $noinline$valueOf(value)));
        $noinline$assertNotEquals(
            $noinline$threeFields($noinline$valueOf(value),
                $noinline$valueOf(value), $noinline$valueOf(value)),
            $noinline$threeFields($noinline$valueOf(value),
                $noinline$valueOf(value + 1), $noinline$valueOf(value)));
        $noinline$assertNotEquals(
            $noinline$threeFields($noinline$valueOf(value),
                $noinline$valueOf(value), $noinline$valueOf(value)),
            $noinline$threeFields($noinline$valueOf(value),
                $noinline$valueOf(value), $noinline$valueOf(value + 1)));
        Object obj = new Object();
        $noinline$assertEquals($noinline$threeFields(obj, obj, obj),
            $noinline$threeFields(obj, obj, obj));

        $noinline$assertNotEquals($noinline$threeFields(obj, obj, obj),
            $noinline$threeFields(null, obj, obj));
        $noinline$assertNotEquals($noinline$threeFields(obj, obj, obj),
            $noinline$threeFields(obj, null, obj));
        $noinline$assertNotEquals($noinline$threeFields(obj, obj, obj),
            $noinline$threeFields(obj, obj, null));

    }

    private static void testPoint() {
        $noinline$assertEquals($noinline$point(-1L, -1L), $noinline$point(-1L, -1L));
        $noinline$assertNotEquals($noinline$point(-1L, -1L), $noinline$point(1L, -1L));
        $noinline$assertNotEquals($noinline$point(-1L, 1L), $noinline$point(-1L, -1L));
    }

    private static Object $noinline$point(long re, long im) {
        return new Point(re, im);
    }

    private static void testJumbo() throws Exception {
        Object obj = new Object();
        $noinline$assertEquals($noinline$jumbo((Object) null), $noinline$jumbo((Object) null));
        $noinline$assertEquals($noinline$jumbo(obj), $noinline$jumbo(obj));
        $noinline$assertEquals($noinline$jumbo($noinline$jumbo(obj)),
            $noinline$jumbo($noinline$jumbo(obj)));

        for (int i = 0; i < 42; ++i) {
            Object lhs = $noinline$jumbo(obj);
            Object rhs = $noinline$jumbo(obj, i, $noinline$valueOf(i));

            $noinline$assertNotEquals(lhs, rhs);
            $noinline$assertEquals(rhs, $noinline$jumbo(obj, i, $noinline$valueOf(i)));
            $noinline$assertNotEquals(rhs, $noinline$jumbo(obj, i, $noinline$valueOf(i + 1)));
            $noinline$assertNotEquals(rhs, $noinline$jumbo(obj, i, $noinline$valueOf((long) i)));
        }
    }

    private static Integer $noinline$valueOf(int value) {
        return Integer.valueOf(value);
    }

    private static Long $noinline$valueOf(long value) {
        return Long.valueOf(value);
    }

    private static Object $noinline$twoFields(Object o1, Object o2) {
        return new Record2(o1, o2);
    }

    private static Object $noinline$threeFields(Object o1, Object o2, Object o3) {
        return new Record3(o1, o2, o3);
    }

    private static Object $noinline$jumbo(Object filler) throws Exception {
        Object[] args = Collections.nCopies(42, filler).toArray();
        return $noinline$jumbo(args);
    }

    private static Object $noinline$jumbo(Object filler, int index, Object oneoff)
        throws Exception {
        Object[] args = Collections.nCopies(42, filler).toArray();
        args[index] = oneoff;
        return $noinline$jumbo(args);
    }

    private static Object $noinline$jumbo(Object[] args) throws Exception {
        Class[] constructorType = Collections.nCopies(42, Object.class).toArray(new Class[42]);

        Constructor c = JumboRecord.class.getDeclaredConstructor(constructorType);
        return c.newInstance(args);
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
        if ($noinline$equals(b, a)) {
            String msg =
                String.format("b (%s[%s]) == a (%s[%s])", b.getClass(), b, a.getClass(), a);
            throw new AssertionError(msg);
        }
        if (!$noinline$notEquals(a, b)) {
            String msg =
                String.format("a (%s[%s]) != b (%s[%s])", a.getClass(), a, b.getClass(), b);
            throw new AssertionError(msg);
        }
        if (!$noinline$notEquals(b, a)) {
            String msg =
                String.format("b (%s[%s]) != a (%s[%s])", b.getClass(), b, a.getClass(), a);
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
    private static native void markAsValue(Class<?> clazz);
}
