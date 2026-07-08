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
import java.time.Instant;
import java.util.concurrent.CountDownLatch;
import java.util.concurrent.atomic.AtomicBoolean;

public final class Main {

    private static Object OBJECT;
    private static Integer INTEGER;

    private static final VarHandle VH;
    private static final VarHandle INTEGER_VH;
    private static final VarHandle HOLDER_INTEGER_VH;
    private static final VarHandle INTEGER_ARRAY_VH;


    static {
        try {
            VH = MethodHandles.lookup()
                .findStaticVarHandle(Main.class, "OBJECT", Object.class);
            INTEGER_VH = MethodHandles.lookup()
                .findStaticVarHandle(Main.class, "INTEGER", Integer.class);
            HOLDER_INTEGER_VH = MethodHandles.lookup()
                .findVarHandle(Holder.class, "field", Integer.class);
            INTEGER_ARRAY_VH = MethodHandles.arrayElementVarHandle(Integer[].class);
        } catch (Exception e) {
            throw new RuntimeException(e);
        }
    }

    private static class Holder {
        public Integer field;
    }

    public static void main(String[] args) throws Exception {
        System.loadLibrary(args[0]);
        if (!valueClassesEnabled()) {
            return;
        }

        testStaticObjectStoreInteger();
        testStaticObjectStoreObject();
        testStaticInteger();
        testInstance();
        testArrays();
        testObjectBitwise();
        testSpuriousCompareAndSet();
        testSpuriousCompareAndExchange();
    }

    private static void testStaticObjectStoreInteger() {
        // Big enough to not be cached in IntegerCache.cache.
        int value = 1_000_000;

        OBJECT = null;

        assertFalse(VH.compareAndSet($noinline$valueOf(value), (Integer) null));
        assertSame(null, OBJECT);

        assertTrue(VH.compareAndSet((Integer) null, $noinline$valueOf(value)));
        assertSame($noinline$valueOf(value), OBJECT);

        assertFalse(VH.compareAndSet($noinline$valueOf(value + 1), $noinline$valueOf(value)));
        assertSame($noinline$valueOf(value), OBJECT);

        assertFalse(VH.compareAndSet((Integer) null, $noinline$valueOf(value)));
        assertSame($noinline$valueOf(value), OBJECT);

        assertTrue(VH.compareAndSet($noinline$valueOf(value), $noinline$valueOf(value + 1)));
        assertSame($noinline$valueOf(value + 1), OBJECT);

        OBJECT = null;

        assertFalse(VH.weakCompareAndSet($noinline$valueOf(value), (Integer) null));
        assertSame(null, OBJECT);

        int RETRIES = 10;
        boolean success = false;
        // May spuriously fail.
        for (int i = 0; i < RETRIES && !success; ++i) {
            success = VH.weakCompareAndSet((Integer) null, $noinline$valueOf(value));
        }
        assertTrue(success);
        assertSame($noinline$valueOf(value), OBJECT);

        assertFalse(VH.weakCompareAndSet($noinline$valueOf(value + 1), $noinline$valueOf(value)));
        assertSame($noinline$valueOf(value), OBJECT);

        assertFalse(VH.weakCompareAndSet((Integer) null, $noinline$valueOf(value)));
        assertSame($noinline$valueOf(value), OBJECT);

        success = false;
        // May spuriously fail.
        for (int i = 0; i < RETRIES && !success; ++i) {
            success = VH.weakCompareAndSet($noinline$valueOf(value), $noinline$valueOf(value + 1));
        }
        assertTrue(success);
        assertSame($noinline$valueOf(value + 1), OBJECT);

        OBJECT = null;

        assertSame(null,
            (Integer) VH.compareAndExchange($noinline$valueOf(value), (Integer) null));
        assertSame(null, OBJECT);

        assertSame(null,
            (Integer) VH.compareAndExchange((Integer) null, $noinline$valueOf(value)));
        assertSame($noinline$valueOf(value), OBJECT);

        assertSame($noinline$valueOf(value),
            (Integer) VH.compareAndExchange(
                $noinline$valueOf(value + 1), $noinline$valueOf(value + 2)));
        assertSame($noinline$valueOf(value), OBJECT);

        assertSame($noinline$valueOf(value),
            (Integer) VH.compareAndExchange(
                $noinline$valueOf(value), $noinline$valueOf(value + 1)));
        assertSame($noinline$valueOf(value + 1), OBJECT);

        Object obj = new Object();

        assertSame($noinline$valueOf(value + 1),
            (Integer) VH.compareAndExchange(obj, $noinline$valueOf(value)));
        assertSame($noinline$valueOf(value + 1), OBJECT);

        assertSame($noinline$valueOf(value + 1),
            (Integer) VH.compareAndExchange($noinline$valueOf(value + 1), obj));
        assertSame(obj, OBJECT);

        assertSame(obj, VH.compareAndExchange(obj, $noinline$valueOf(value)));
        assertSame($noinline$valueOf(value), OBJECT);
    }

   private static void testStaticObjectStoreObject() {
        // Big enough to not be cached in IntegerCache.cache.
        int value = 1_000_000;

        OBJECT = null;

        assertFalse(VH.compareAndSet($noinline$erased(value), null));
        assertSame(null, OBJECT);

        assertTrue(VH.compareAndSet(null, $noinline$erased(value)));
        assertSame($noinline$valueOf(value), OBJECT);

        assertFalse(VH.compareAndSet($noinline$erased(value + 1), $noinline$erased(value)));
        assertSame($noinline$valueOf(value), OBJECT);

        assertFalse(VH.compareAndSet(null, $noinline$erased(value)));
        assertSame($noinline$valueOf(value), OBJECT);

        assertTrue(VH.compareAndSet($noinline$erased(value), $noinline$erased(value + 1)));
        assertSame($noinline$valueOf(value + 1), OBJECT);

        OBJECT = null;

        assertSame(null, VH.compareAndExchange($noinline$erased(value), (Object) null));
        assertSame(null, OBJECT);

        assertSame(null, VH.compareAndExchange((Object) null, $noinline$erased(value)));
        assertSame($noinline$valueOf(value), OBJECT);

        assertSame($noinline$valueOf(value),
            VH.compareAndExchange($noinline$erased(value + 1), $noinline$erased(value + 2)));
        assertSame($noinline$valueOf(value), OBJECT);

        assertSame($noinline$valueOf(value),
            VH.compareAndExchange($noinline$erased(value), $noinline$erased(value + 1)));
        assertSame($noinline$valueOf(value + 1), OBJECT);

        Object obj = new Object();

        assertSame($noinline$valueOf(value + 1),
            VH.compareAndExchange(obj, $noinline$erased(value)));
        assertSame($noinline$valueOf(value + 1), OBJECT);

        assertSame($noinline$valueOf(value + 1),
            VH.compareAndExchange($noinline$erased(value + 1), obj));
        assertSame(obj, OBJECT);

        assertSame(obj, VH.compareAndExchange(obj, $noinline$erased(value)));
        assertSame($noinline$valueOf(value), OBJECT);
    }

    private static void testStaticInteger() {
        // Big enough to not be cached in Integer.cache.
        int value = 1_000_000;

        INTEGER = null;

        assertFalse(INTEGER_VH.compareAndSet($noinline$valueOf(value), (Integer) null));
        assertSame(null, INTEGER);

        assertTrue(INTEGER_VH.compareAndSet(null, $noinline$valueOf(value)));
        assertSame($noinline$valueOf(value), INTEGER);

        assertFalse(
            INTEGER_VH.compareAndSet($noinline$valueOf(value + 1), $noinline$valueOf(value)));
        assertSame($noinline$valueOf(value), INTEGER);

        assertFalse(INTEGER_VH.compareAndSet(null, $noinline$valueOf(value)));
        assertSame($noinline$valueOf(value), INTEGER);

        assertTrue(
            INTEGER_VH.compareAndSet($noinline$valueOf(value), $noinline$valueOf(value + 1)));
        assertSame($noinline$valueOf(value + 1), INTEGER);

        INTEGER = null;

        assertSame(null,
            (Integer) INTEGER_VH.compareAndExchange($noinline$valueOf(value), (Integer) null));
        assertSame(null, INTEGER);

        assertSame(null,
            (Integer) INTEGER_VH.compareAndExchange((Integer) null, $noinline$valueOf(value)));
        assertSame($noinline$valueOf(value), INTEGER);

        assertSame($noinline$valueOf(value),
            (Integer) INTEGER_VH.compareAndExchange(
                $noinline$erased(value + 1), $noinline$erased(value + 2)));
        assertSame($noinline$valueOf(value), INTEGER);

        assertSame($noinline$valueOf(value),
            (Integer) INTEGER_VH.compareAndExchange(
                $noinline$valueOf(value), $noinline$valueOf(value + 1)));
        assertSame($noinline$valueOf(value + 1), INTEGER);

        try {
            Object obj = new Object();
            INTEGER_VH.compareAndExchange(obj, $noinline$valueOf(value));
            fail("Should not be possible to store Object into Integer field");
        } catch (ClassCastException expected) {}
    }

    private static void testInstance() {
        Holder h = new Holder();
        // Big enough to not be cached in Integer.cache.
        int value = 1_000_000;

        assertFalse(HOLDER_INTEGER_VH.compareAndSet(h, $noinline$valueOf(value), (Integer) null));
        assertSame(null, h.field);

        assertTrue(HOLDER_INTEGER_VH.compareAndSet(h, (Integer) null, $noinline$valueOf(value)));
        assertSame($noinline$valueOf(value), h.field);

        assertFalse(
            HOLDER_INTEGER_VH.compareAndSet(
                h, $noinline$valueOf(value + 1), $noinline$valueOf(value)));
        assertSame($noinline$valueOf(value), h.field);

        assertFalse(HOLDER_INTEGER_VH.compareAndSet(h, (Integer) null, $noinline$valueOf(value)));
        assertSame($noinline$valueOf(value), h.field);

        assertTrue(HOLDER_INTEGER_VH.compareAndSet(
            h, $noinline$valueOf(value), $noinline$valueOf(value + 1)));
        assertSame($noinline$valueOf(value + 1), h.field);

        h.field = null;

        assertSame(null,
            (Integer) HOLDER_INTEGER_VH.compareAndExchange(
                h, $noinline$valueOf(value), (Integer) null));
        assertSame(null, h.field);

        assertSame(null,
            (Integer) HOLDER_INTEGER_VH.compareAndExchange(
                h, (Integer) null, $noinline$valueOf(value)));
        assertSame($noinline$valueOf(value), h.field);

        assertSame($noinline$valueOf(value),
            (Integer) HOLDER_INTEGER_VH.compareAndExchange(
                h, $noinline$erased(value + 1), $noinline$erased(value + 2)));
        assertSame($noinline$valueOf(value), h.field);

        assertSame($noinline$valueOf(value),
            (Integer) HOLDER_INTEGER_VH.compareAndExchange(
                h, $noinline$valueOf(value), $noinline$valueOf(value + 1)));
        assertSame($noinline$valueOf(value + 1), h.field);
    }

    private static void testArrays() {
        Integer[] arr = new Integer[1];

        // Big enough to not be cached in Integer.cache.
        int value = 1_000_000;

        assertFalse(
            INTEGER_ARRAY_VH.compareAndSet(arr, 0, $noinline$valueOf(value), (Integer) null));
        assertSame(null, arr[0]);

        assertTrue(
            INTEGER_ARRAY_VH.compareAndSet(arr, 0, (Integer) null, $noinline$valueOf(value)));
        assertSame($noinline$valueOf(value), arr[0]);

        assertFalse(
            INTEGER_ARRAY_VH.compareAndSet(
                arr, 0, $noinline$valueOf(value + 1), $noinline$valueOf(value)));
        assertSame($noinline$valueOf(value), arr[0]);

        assertFalse(
            INTEGER_ARRAY_VH.compareAndSet(arr, 0, (Integer) null, $noinline$valueOf(value)));
        assertSame($noinline$valueOf(value), arr[0]);

        assertTrue(
            INTEGER_ARRAY_VH.compareAndSet(
                arr, 0, $noinline$valueOf(value), $noinline$valueOf(value + 1)));
        assertSame($noinline$valueOf(value + 1), arr[0]);

        arr[0] = null;

        assertSame(null,
            (Integer) INTEGER_ARRAY_VH.compareAndExchange(
                arr, 0, $noinline$valueOf(value), (Integer) null));
        assertSame(null, arr[0]);

        assertSame(null,
            (Integer) INTEGER_ARRAY_VH.compareAndExchange(
                arr, 0, (Integer) null, $noinline$valueOf(value)));
        assertSame($noinline$valueOf(value), arr[0]);

        assertSame($noinline$valueOf(value),
            (Integer) INTEGER_ARRAY_VH.compareAndExchange(
                arr, 0, $noinline$erased(value + 1), $noinline$erased(value + 2)));
        assertSame($noinline$valueOf(value), arr[0]);

        assertSame($noinline$valueOf(value),
            (Integer) INTEGER_ARRAY_VH.compareAndExchange(
                arr, 0, $noinline$valueOf(value), $noinline$valueOf(value + 1)));
        assertSame($noinline$valueOf(value + 1), arr[0]);
    }

    private static void testObjectBitwise() {
        // `Integer` is still not `int`.
        try {
            int ignored = (int) VH.getAndBitwiseAnd((int) 1);
            fail("Unreachable");
        } catch (UnsupportedOperationException expected) {}
        try {
            Integer ignored = (Integer) VH.getAndBitwiseAnd(Integer.valueOf(1));
            fail("Unreachable");
        } catch (UnsupportedOperationException expected) {}

        try {
            int ignored = (int) INTEGER_VH.getAndBitwiseAnd((int) 1);
            fail("Unreachable");
        } catch (UnsupportedOperationException expected) {}
        try {
            Integer ignored = (Integer) INTEGER_VH.getAndBitwiseAnd(Integer.valueOf(1));
            fail("Unreachable");
        } catch (UnsupportedOperationException expected) {}

        Holder h = new Holder();
        try {
            int ignored = (int) HOLDER_INTEGER_VH.getAndBitwiseAnd(h, (int) 1);
            fail("Unreachable");
        } catch (UnsupportedOperationException expected) {}
        try {
            Integer ignored = (Integer) HOLDER_INTEGER_VH.getAndBitwiseAnd(h, Integer.valueOf(1));
            fail("Unreachable");
        } catch (UnsupportedOperationException expected) {}

        Integer[] arr = new Integer[1];
        try {
            int ignored = (int) INTEGER_ARRAY_VH.getAndBitwiseAnd(arr, 0, (int) 1);
            fail("Unreachable");
        } catch (UnsupportedOperationException expected) {}
        try {
            Integer ignored =
                (Integer) INTEGER_ARRAY_VH.getAndBitwiseAnd(arr, 0, Integer.valueOf(1));
            fail("Unreachable");
        } catch (UnsupportedOperationException expected) {}
    }

    private static void testSpuriousCompareAndSet() throws Exception {
        int value = 1_000_001;
        INTEGER = $noinline$valueOf(value);
        AtomicBoolean stop = new AtomicBoolean(false);

        Thread t1 = new Thread(() -> {
            while (!stop.get()) {
                INTEGER_VH.setVolatile($noinline$valueOf(value));
            }
        });
        Thread t2 = new Thread(() -> {
            try {
                for (int i = 0; i < 1_000_000; ++i) {
                    Integer expected = $noinline$valueOf(value);
                    Integer desired = $noinline$valueOf(value + 1);
                    assertTrue(INTEGER_VH.compareAndSet(expected, desired));
                    INTEGER = $noinline$valueOf(value);
                }
            } finally {
                stop.set(true);
            }
        });

        t1.start();
        t2.start();

        t1.join();
        t2.join();
    }

    private static void testSpuriousCompareAndExchange() throws Exception {
        int value = 1_000_001;
        INTEGER = $noinline$valueOf(value);
        AtomicBoolean stop = new AtomicBoolean(false);

        Thread t1 = new Thread(() -> {
            while (!stop.get()) {
                INTEGER_VH.setVolatile($noinline$valueOf(value));
            }
        });
        Thread t2 = new Thread(() -> {
            try {
                for (int i = 0; i < 1_000_000; ++i) {
                    Integer expected = $noinline$valueOf(value);
                    Integer desired = $noinline$valueOf(value + 1);
                    Integer result = (Integer) INTEGER_VH.compareAndExchange(expected, desired);
                    assertSame(expected, result);
                    INTEGER = $noinline$valueOf(value);
                }
            } finally {
                stop.set(true);
            }
        });

        t1.start();
        t2.start();

        t1.join();
        t2.join();
    }

    private static void fail(String reason) {
        throw new AssertionError(reason);
    }

    private static Object $noinline$erased(int value) {
        return value;
    }

    private static Integer $noinline$valueOf(int value) {
        return value;
    }

    private static void assertSame(Object expected, Object actual) {
        if (expected != actual) {
            throw new AssertionError("expected [%s] != actual [%s]".formatted(expected, actual));
        }
    }

    private static void assertTrue(boolean result) {
        if (!result) {
            throw new AssertionError("Expected: true, got: false");
        }
    }

    private static void assertFalse(boolean result) {
        if (result) {
            throw new AssertionError("Expected: false, got: true");
        }
    }

    private static native boolean valueClassesEnabled();
}
