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

        if (args.length < 2) {
            throw new IllegalArgumentException("Missing variant argument!");
        }
        String variant = args[1];

        // The key distinction between optional and required app images: optional app images let us
        // run AOT app code even when the app image is missing or explicitly bypassed.
        boolean expectImage;
        boolean expectInterpreted;
        switch (variant) {
            case "--optional-image-loaded":
                expectImage = true;
                expectInterpreted = false;
                break;
            case "--optional-image-missing":
                expectImage = false;
                expectInterpreted = false;
                break;
            case "--required-image-missing":
                expectImage = false;
                expectInterpreted = true;
                break;
            default:
                throw new IllegalArgumentException("Unknown test variant: " + variant);
        }

        // Validate app image loading and class init.
        assertEquals("App image loaded status", expectImage,
                checkAppImageLoaded("2410-app-images-optional"));

        assertEquals("PreInitClass in image status", expectImage,
                checkAppImageContains(PreInitClass.class));
        assertEquals("PreInitClass2 in image status", expectImage,
                checkAppImageContains(PreInitClass2.class));
        assertEquals("NonImageClass in image status", false,
                checkAppImageContains(NonImageClass.class));

        assertEquals("PreInitClass initialized status", expectImage,
                checkInitialized(PreInitClass.class));
        assertEquals("PreInitClass2 initialized status", expectImage,
                checkInitialized(PreInitClass2.class));

        // Validate AOT (or interpreted) execution of profiled and non-profiled methods.
        PreInitClass.assertInterpreted(expectInterpreted);
        PreInitClass2.assertInterpreted(expectInterpreted);
        NonImageClass.assertInterpreted();
    }

    public static void assertEquals(String message, boolean expected, boolean actual) {
        if (expected != actual) {
            throw new AssertionError(message + ": expected " + expected + ", got " + actual);
        }
    }

    public static void assertEquals(String message, int expected, int actual) {
        if (expected != actual) {
            throw new AssertionError(message + ": expected " + expected + ", got " + actual);
        }
    }

    public static native boolean checkAppImageContains(Class<?> klass);
    public static native boolean checkAppImageLoaded(String name);
    public static native boolean checkInitialized(Class<?> klass);
    public static native boolean isInterpreted();
}

class PreInitClass {
    public static int val = 0;
    static {
        val = 42;
    }
    public static void assertInterpreted(boolean expectInterpreted) {
        Main.assertEquals("PreInitClass.assertInterpreted status", expectInterpreted,
                Main.isInterpreted());
        Main.assertEquals("PreInitClass val integrity", 42, val);
    }
}

class PreInitClass2 {
    public static int val = 0;
    static {
        val = 24;
    }
    public static void assertInterpreted(boolean expectInterpreted) {
        Main.assertEquals("PreInitClass2.assertInterpreted status", expectInterpreted,
                Main.isInterpreted());
        Main.assertEquals("PreInitClass2 val integrity", 24, val);
    }
}

class NonImageClass {
    public static void assertInterpreted() {
        // Non-profile method must always run as interpreted (AOT compilation bypassed)
        Main.assertEquals("NonImageClass.assertInterpreted status", true,
                Main.isInterpreted());
    }
}
