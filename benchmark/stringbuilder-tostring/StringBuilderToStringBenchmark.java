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

/**
 * Benchmarks for {@code StringBuilder.toString()}.
 *
 */
public class StringBuilderToStringBenchmark {
    private static final int SHORT_LENGTH = 64;
    private static final int LENGTH = 1024;
    private static final int LARGE_LENGTH = 64 * 1024;

    private static final StringBuilder ASCII_SHORT = ascii(SHORT_LENGTH);
    private static final StringBuilder ASCII = ascii(LENGTH);
    private static final StringBuilder ASCII_LARGE = ascii(LARGE_LENGTH);
    /** Latin Small Letter E with Acute (é) */
    private static final char NON_ASCII = '\u00e9';
    /** U+4E2D switches the builder to use UTF-16. */
    private static final char NON_LATIN1 = '\u4e2d';

    private static final StringBuilder ASCII_THEN_NON_ASCII =
            withCharAt(LENGTH, LENGTH - 1, NON_ASCII);
    private static final StringBuilder NON_ASCII_FIRST = withCharAt(LENGTH, 0, NON_ASCII);
    private static final StringBuilder ASCII_WITH_NUL = withCharAt(LENGTH, LENGTH / 2, '\0');
    private static final StringBuilder UTF16 = withCharAt(LENGTH, LENGTH / 2, NON_LATIN1);

    /** Chars 0x01..0x7f repeated, excludes NUL. */
    private static StringBuilder ascii(int length) {
        StringBuilder sb = new StringBuilder(length);
        for (int i = 0; i < length; ++i) {
            sb.append((char) (1 + (i % 0x7f)));
        }
        return sb;
    }

    private static StringBuilder withCharAt(int length, int index, char c) {
        StringBuilder sb = ascii(length);
        sb.setCharAt(index, c);
        return sb;
    }

    public static String $noinline$toString(StringBuilder sb) {
        return sb.toString();
    }

    /**
     * Consumes the result so the allocation cannot be optimized away.
     */
    private static void run(StringBuilder sb, int count) {
        int sum = 0;
        for (int i = 0; i < count; ++i) {
            sum += $noinline$toString(sb).length();
        }
        if (sum != count * sb.length()) {
            throw new AssertionError();
        }
    }

    public void timeAsciiShort(int count) {
        run(ASCII_SHORT, count);
    }

    public void timeAscii(int count) {
        run(ASCII, count);
    }

    public void timeAsciiLarge(int count) {
        run(ASCII_LARGE, count);
    }

    /** The ASCII scan runs almost to the end before failing. */
    public void timeAsciiThenNonAscii(int count) {
        run(ASCII_THEN_NON_ASCII, count);
    }

    /** The ASCII scan bails on the first byte, so its work is pure overhead. */
    public void timeNonAsciiFirst(int count) {
        run(NON_ASCII_FIRST, count);
    }

    /** NUL is excluded from ASCII for compression (see IsASCII), so this stays uncompressed. */
    public void timeAsciiWithNul(int count) {
        run(ASCII_WITH_NUL, count);
    }

    /** Inflated to UTF-16, so this goes through AllocFromUtf16ByteArray. */
    public void timeUtf16(int count) {
        run(UTF16, count);
    }
}
