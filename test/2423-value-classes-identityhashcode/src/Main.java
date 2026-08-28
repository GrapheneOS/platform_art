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

import java.time.LocalDateTime;
import java.util.Optional;

public class Main {
    public static void main(String[] args) throws Exception {
        System.loadLibrary(args[0]);
        if (!valueClassesEnabled()) {
            return;
        }

        assertSameIdentityHashCode($noinline$identity(Boolean.TRUE),
            $noinline$identity(Boolean.TRUE));
        // We can afford to have a hash function which distinguishes Boolean.TRUE
        // and Boolean.FALSE
        assertDifferentIdentityHashCode($noinline$identity(Boolean.TRUE),
            $noinline$identity(Boolean.FALSE));

        int[] ints = { -1_000_000, -1000, -100, -42, 0, 42, 100, 1000, 1_000_000 };

        for (int i : ints) {
            assertSameIdentityHashCode($noinline$valueOf(i), $noinline$valueOf(i));
            assertSameIdentityHashCode($noinline$new(i), $noinline$valueOf(i));
        }

        long[] longs = { -1_000_000, -1000, -100, -42, 0, 42, 100, 1000, 1_000_000 };

        for (long l : longs) {
            assertSameIdentityHashCode($noinline$valueOf(l), $noinline$valueOf(l));
            assertSameIdentityHashCode($noinline$new(l), $noinline$valueOf(l));
        }

        // This is just a sanity check:
        for (int i = -100; i < 101; ++i) {
            for (int j = -101; j < 101; ++j) {
                if (i != j) {
                    assertDifferentIdentityHashCode($noinline$valueOf(i), $noinline$valueOf(j));
                    assertDifferentIdentityHashCode(
                        $noinline$valueOf((long) i),
                        $noinline$valueOf((long) j));
                }
            }
        }

        LocalDateTime ldt = LocalDateTime.now();
        assertSameIdentityHashCode($noinline$identity(ldt), $noinline$identity(ldt));

        assertSameIdentityHashCode(
            Optional.of($noinline$identity("str")),
            Optional.of($noinline$identity("str")));

        assertSameIdentityHashCode(Optional.empty(), Optional.empty());
        assertSameIdentityHashCode(deepOptional(Optional.empty()), deepOptional(Optional.empty()));
        assertSameIdentityHashCode(
            deepOptional($noinline$identity("str")),
            deepOptional($noinline$identity("str")));

        assertSameIdentityHashCode(
            nestedRecord2($noinline$valueOf(1)),
            nestedRecord2($noinline$valueOf(1)));

        assertSameIdentityHashCode(new JumboRecord(null), new JumboRecord(null));
        assertSameIdentityHashCode(
            new JumboRecord($noinline$valueOf(1L)),
            new JumboRecord($noinline$valueOf(1L)));

        Object seed = new Object();

        assertSameIdentityHashCode(new JumboRecord(seed), new JumboRecord(seed));
        assertSameIdentityHashCode(
            new JumboRecord(new JumboRecord(seed)),
            new JumboRecord(new JumboRecord(seed)));
        assertSameIdentityHashCode(
            new JumboRecord(new JumboRecord(null)),
            new JumboRecord(new JumboRecord(null)));

        assertSameIdentityHashCode(
            nestedRecord2($noinline$valueOf(1), $noinline$valueOf(2)),
            nestedRecord2($noinline$valueOf(1), $noinline$valueOf(2)));

        assertSameIdentityHashCode(
            $noinline$identity(new NoFields()), $noinline$identity(new NoFields()));

        assertSameIdentityHashCode($noinline$allTypes(seed), $noinline$allTypes(seed));

        assertDifferentIdentityHashCode(
            new AllTypes(true,  (byte) 1, 'a', (short) 1, 1, 1f, 1L, 1d, seed),
            new AllTypes(false, (byte) 1, 'a', (short) 1, 1, 1f, 1L, 1d, seed));
        assertDifferentIdentityHashCode(
            new AllTypes(true, (byte) 1, 'a', (short) 1, 1, 1f, 1L, 1d, seed),
            new AllTypes(true, (byte) 2, 'a', (short) 1, 1, 1f, 1L, 1d, seed));
        assertDifferentIdentityHashCode(
            new AllTypes(true, (byte) 1, 'a', (short) 1, 1, 1f, 1L, 1d, seed),
            new AllTypes(true, (byte) 1, 'b', (short) 1, 1, 1f, 1L, 1d, seed));
        assertDifferentIdentityHashCode(
            new AllTypes(true, (byte) 1, 'a', (short) 1, 1, 1f, 1L, 1d, seed),
            new AllTypes(true, (byte) 1, 'a', (short) 2, 1, 1f, 1L, 1d, seed));
        assertDifferentIdentityHashCode(
            new AllTypes(true, (byte) 1, 'a', (short) 1, 1, 1f, 1L, 1d, seed),
            new AllTypes(true, (byte) 1, 'a', (short) 1, 2, 1f, 1L, 1d, seed));
        assertDifferentIdentityHashCode(
            new AllTypes(true, (byte) 1, 'a', (short) 1, 1, 1f, 1L, 1d, seed),
            new AllTypes(true, (byte) 1, 'a', (short) 1, 1, 2f, 1L, 1d, seed));
        assertDifferentIdentityHashCode(
            new AllTypes(true, (byte) 1, 'a', (short) 1, 1, 1f, 1L, 1d, seed),
            new AllTypes(true, (byte) 1, 'a', (short) 1, 1, 1f, 2L, 1d, seed));
        assertDifferentIdentityHashCode(
            new AllTypes(true, (byte) 1, 'a', (short) 1, 1, 1f, 1L, 1d, seed),
            new AllTypes(true, (byte) 1, 'a', (short) 1, 1, 1f, 1L, 2d, seed));
        assertDifferentIdentityHashCode(
            new AllTypes(true, (byte) 1, 'a', (short) 1, 1, 1f, 1L, 1d, seed),
            new AllTypes(true, (byte) 1, 'a', (short) 1, 1, 1f, 1L, 1d, new Object()));

        assertSameIdentityHashCode($noinline$baseImpl(seed, 10),
                                   $noinline$baseImpl(seed, 10));
        assertDifferentIdentityHashCode($noinline$baseImpl(seed, 10),
                                        $noinline$baseImpl(seed, 11));

        assertSameIdentityHashCode($noinline$class62(null), $noinline$class62(null));
        assertSameIdentityHashCode($noinline$class62(seed), $noinline$class62(seed));
        assertSameIdentityHashCode($noinline$class62($noinline$class62(seed)),
                                   $noinline$class62($noinline$class62(seed)));
        assertSameIdentityHashCode($noinline$class62(seed, $noinline$valueOf(1)),
                                   $noinline$class62(seed, $noinline$valueOf(1)));
        assertDifferentIdentityHashCode($noinline$class62(seed, $noinline$valueOf(1)),
                                        $noinline$class62(seed, $noinline$valueOf(2)));

        assertDifferentIdentityHashCode($noinline$class33(seed, 10), $noinline$class33(seed, 11));

        assertSameIdentityHashCode($noinline$class33(seed, 100), $noinline$class33(seed, 100));
    }

    private static void assertSameIdentityHashCode(Object lhs, Object rhs) {
        int lhsHash = System.identityHashCode(lhs);
        int rhsHash = System.identityHashCode(rhs);

        if (lhsHash != rhsHash) {
            String msg = "System.identityHashCode(%s) != System.identityHashCode(%s) (%d != %d)"
                .formatted(lhs, rhs, lhsHash, rhsHash);
            throw new AssertionError(msg);
        }

        int lshHashRepeat = System.identityHashCode(lhs);
        if (lhsHash != lshHashRepeat) {
            String msg = "Identity hash code should be idempotent: System.identityHashCode(%s)"
                + " returned %d and %d";
            throw new AssertionError(msg.formatted(lhs, lhsHash, lshHashRepeat));
        }

        int rshHashRepeat = System.identityHashCode(rhs);
        if (rhsHash != rshHashRepeat) {
            String msg = "Identity hash code should be idempotent: System.identityHashCode(%s)"
                + " returned %d and %d";
            throw new AssertionError(msg.formatted(rhs, rhsHash, rshHashRepeat));
        }
    }

    private static void assertDifferentIdentityHashCode(Object lhs, Object rhs) {
        int lhsHash = System.identityHashCode(lhs);
        int rhsHash = System.identityHashCode(rhs);

        if (lhsHash == rhsHash) {
            String msg = "System.identityHashCode(%s) == System.identityHashCode(%s) (%d == %d)"
                .formatted(lhs, rhs, lhsHash, rhsHash);
            throw new AssertionError(msg);
        }
    }

    private static Object $noinline$identity(Object obj) {
        return obj;
    }

    private static Boolean $noinline$valueOf(boolean value) {
        return new Boolean(value);
    }

    private static Integer $noinline$valueOf(int value) {
        return Integer.valueOf(value);
    }

    private static Integer $noinline$new(int value) {
        return new Integer(value);
    }

    private static Long $noinline$valueOf(long value) {
        return Long.valueOf(value);
    }

    private static Long $noinline$new(long value) {
        return new Long(value);
    }

    private static AllTypes $noinline$allTypes(Object obj) {
        return new AllTypes(true, (byte) 1, 'a', (short) 1, 1, 1f, 1L, 1d, obj);
    }

    private static Base $noinline$baseImpl(Object obj, int val) {
        return new BaseImpl(obj, val);
    }

    private static Class33 $noinline$class33(Object obj, int val) {
        return new Class33(obj, val);
    }

    private static Class62 $noinline$class62(Object obj) {
        return new Class62(obj, obj);
    }

    private static Class62 $noinline$class62(Object obj, Object obj2) {
        return new Class62(obj, obj2);
    }

    private static Optional deepOptional(Object seed) {
        Optional optional = Optional.ofNullable(seed);
        for (int i = 0; i < 5000; ++i) {
            optional = Optional.of(optional);
        }
        return optional;
    }

    private static Record2 nestedRecord2(Object seed) {
        Record2 record2 = new Record2(seed, seed);
        for (int i = 0; i < 5000; ++i) {
            record2 = new Record2(record2, record2);
        }
        return record2;
    }

    private static Record2 nestedRecord2(Object seed1, Object seed2) {
        Object left = seed1;
        Object right = seed2;
        for (int i = 0; i < 5000; ++i) {
            Object old_left = left;
            left = new Record2(left, right);
            right = new Record2(right, old_left);
        }
        return new Record2(left, right);
    }

    private static native boolean valueClassesEnabled();
}
