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

import java.nio.charset.StandardCharsets;

/** Benchmarks for `new String(byte[], UTF_8)`. */

public class StringFromBytesBenchmark {
    private static final byte[] ASCII_64 = ascii(64);
    private static final byte[] ASCII_1K = ascii(1024);
    private static final byte[] ASCII_4M = ascii(4 * 1024 * 1024);
    private static final byte[] ASCII_WITH_NUL_1K = asciiWithNulAt(1024, 512);
    private static final byte[] ASCII_THEN_NON_ASCII_1K = asciiThenNonAscii(1024);

    /** Bytes 0x01..0x7f repeated, excludes NUL. */
    private static byte[] ascii(int length) {
        byte[] bytes = new byte[length];
        for (int i = 0; i < length; ++i) {
            bytes[i] = (byte) (1 + (i % 0x7f));
        }
        return bytes;
    }

    private static byte[] asciiWithNulAt(int length, int nulIndex) {
        byte[] bytes = ascii(length);
        bytes[nulIndex] = 0;
        return bytes;
    }

    /** ASCII except for a single é (U+00E9) occupying the last two bytes. */
    private static byte[] asciiThenNonAscii(int length) {
        byte[] bytes = ascii(length);
        bytes[length - 2] = (byte) 0xc3;
        bytes[length - 1] = (byte) 0xa9;
        return bytes;
    }

    public static String $noinline$decode(byte[] bytes) {
        return new String(bytes, StandardCharsets.UTF_8);
    }

    public void timeAsciiShort(int count) {
        byte[] bytes = ASCII_64;
        for (int i = 0; i < count; ++i) {
            $noinline$decode(bytes);
        }
    }

    public void timeAsciiLarge(int count) {
        byte[] bytes = ASCII_4M;
        for (int i = 0; i < count; ++i) {
            $noinline$decode(bytes);
        }
    }

    public void timeAscii(int count) {
        byte[] bytes = ASCII_1K;
        for (int i = 0; i < count; ++i) {
            $noinline$decode(bytes);
        }
    }

    public void timeAsciiWithNul(int count) {
        byte[] bytes = ASCII_WITH_NUL_1K;
        for (int i = 0; i < count; ++i) {
            $noinline$decode(bytes);
        }
    }

    public void timeAsciiThenNonAscii(int count) {
        byte[] bytes = ASCII_THEN_NON_ASCII_1K;
        for (int i = 0; i < count; ++i) {
            $noinline$decode(bytes);
        }
    }
}
