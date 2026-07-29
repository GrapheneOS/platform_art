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

package com.android.ahat;

import org.junit.Test;
import java.net.URI;

import static org.junit.Assert.assertEquals;

public class DocStringTest {
  @Test
  public void testImage() {
    URI uri = DocString.uri("bitmap?id=0x1234");
    DocString doc = DocString.image(uri, "bitmap image");
    assertEquals("<img alt=\"bitmap image\" src=\"bitmap?id=0x1234\" />", doc.html());
  }

  @Test
  public void testImagePreview() {
    URI uri = DocString.uri("bitmap?id=0x1234");
    DocString doc = DocString.imagePreview(uri, "bitmap image");
    assertEquals("<img class=\"preview\" alt=\"bitmap image\" src=\"bitmap?id=0x1234\" />", doc.html());
  }

  @Test
  public void testLinkedPreviewImage() {
    URI uri = DocString.uri("bitmap?id=0x1234");
    DocString image = DocString.imagePreview(uri, "bitmap image");
    DocString link = DocString.link(uri, image);
    assertEquals(
        "<a href=\"bitmap?id=0x1234\"><img class=\"preview\" alt=\"bitmap image\" src=\"bitmap?id=0x1234\" /></a>",
        link.html());
  }
}
