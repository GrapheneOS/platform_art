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

public class IMTConflict {
    public interface ConflictingInterface {
        // These methods are mathematically guaranteed to collide in the same IMT slot (modulo 43)
        // because their name hashes are all congruent to 0 modulo 43:
        // hash("be") = 98 * 31 + 101 = 3139 = 73 * 43
        // hash("cq") = 99 * 31 + 113 = 3182 = 74 * 43
        // hash("fj") = 102 * 31 + 106 = 3268 = 76 * 43
        // hash("gv") = 103 * 31 + 118 = 3311 = 77 * 43
        void be();
        void cq();
        void fj();
        void gv();
    }

    public static class ConflictingClass implements ConflictingInterface {
        public void be() {}
        public void cq() {}
        public void fj() {}
        public void gv() {}
    }
}
