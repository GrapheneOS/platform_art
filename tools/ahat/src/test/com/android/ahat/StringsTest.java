/*
 * Copyright (C) 2025 The Android Open Source Project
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

import static org.junit.Assert.assertEquals;
import static org.junit.Assert.assertFalse;
import static org.junit.Assert.assertNotEquals;
import static org.junit.Assert.assertNotNull;
import static org.junit.Assert.assertTrue;

import com.android.ahat.heapdump.AhatInstance;
import com.android.ahat.heapdump.AhatSnapshot;
import com.android.ahat.heapdump.DuplicateStringInfo;
import com.android.ahat.heapdump.Reachability;

import org.junit.Test;

import java.io.IOException;
import java.util.ArrayList;
import java.util.List;

public class StringsTest {

  private static class MockDoc implements Doc {
    List<String> columns = new ArrayList<>();
    List<List<String>> rows = new ArrayList<>();
    private Column[] mCurrentColumns;

    @Override public void title(String format, Object... args) {}
    @Override public void menu(DocString string) {}
    @Override public void section(String title) {}
    @Override public void println(DocString string) {}
    @Override public void big(DocString string) {}
    @Override public void table(Column... columns) {
      mCurrentColumns = columns;
      for (Column c : columns) {
        if (c.visible) {
          if (c.heading != null) {
            this.columns.add(c.heading.html());
          } else {
            this.columns.add("");
          }
        }
      }
    }
    @Override public void table(DocString description, List<Column> subcols, List<Column> cols) {}
    @Override public void row(DocString... values) {
      if (mCurrentColumns == null) {
        throw new IllegalStateException("table method must be called before row");
      }
      List<String> row = new ArrayList<>();
      for (int i = 0; i < values.length; i++) {
        if (mCurrentColumns[i].visible) {
          row.add(values[i].html());
        }
      }
      rows.add(row);
    }
    @Override public void descriptions() {}
    @Override public void description(DocString key, DocString value) {}
    @Override public void end() {}
    @Override public void close() {}
  }

  @Test
  public void testDuplicateStrings() throws IOException {
    TestDump dump = TestDump.getTestDump();
    AhatSnapshot snapshot = dump.getAhatSnapshot();

    // Verify duplicates are found
    List<List<AhatInstance>> duplicates = snapshot.getDuplicateStrings();
    assertFalse("Duplicate strings should be found", duplicates.isEmpty());

    boolean foundDuplicate = false;
    for (List<AhatInstance> list : duplicates) {
      if (list.size() >= 2) {
        String value = list.get(0).asString();
        if ("duplicate".equals(value)) {
          foundDuplicate = true;
          break;
        }
      }
    }
    assertTrue("Should find specific duplicate string 'duplicate'", foundDuplicate);
  }

  /**
   * We have 7 "UTF-8" strings. 6 are in "app" heap and one in "image" heap.
   * After we filter duplicates we don't display "UTF-8" with only one duplicate in "image" heap.
   */
  @Test
  public void testDuplicateStringsAcrossHeaps() throws IOException {
    TestDump dump = TestDump.getTestDump("O.hprof", null, null, Reachability.STRONG);
    AhatSnapshot snapshot = dump.getAhatSnapshot();

    // Verify duplicates are found
    List<List<AhatInstance>> duplicates = snapshot.getDuplicateStrings();
    assertFalse("Duplicate strings should be found", duplicates.isEmpty());

    List<List<AhatInstance>> foundDuplicates =
            duplicates.stream().filter(t -> t.getFirst().asString().equals("UTF-8")).toList();

    assertEquals("Should find one lists of string 'UTF-8'", 1, foundDuplicates.size());
    assertTrue("All strings are from app heap only",
            foundDuplicates.getFirst().stream().allMatch(
                    string -> string.getHeap().getName().equals("app")));
  }

  @Test
  public void testDuplicateStringsSize() throws IOException {
    TestDump dump = TestDump.getTestDump();
    AhatSnapshot snapshot = dump.getAhatSnapshot();
    StringsHandler handler = new StringsHandler(snapshot);
    MockDoc doc = new MockDoc();

    Query query = new Query(DocString.uri("strings"));
    handler.handle(doc, query);

    // Find the row for "duplicate"
    List<String> duplicateRow = null;
    for (List<String> row : doc.rows) {
      // The last column is "Value".
      String valueCol = row.get(row.size() - 1);
      if (valueCol.contains("duplicate")) {
        duplicateRow = row;
        break;
      }
    }
    assertTrue("Row for 'duplicate' string not found", duplicateRow != null);

    // Find the instances for "duplicate"
    List<AhatInstance> instances = null;
    for (List<AhatInstance> list : snapshot.getDuplicateStrings()) {
      if ("duplicate".equals(list.get(0).asString())) {
        instances = list;
        break;
      }
    }

    long expectedSize = 0;
    for (AhatInstance inst : instances) {
        expectedSize += inst.getTotalRetainedSize().getSize();
    }
    int totalSizeIdx = snapshot.isDiffed() ? 3 : 2;
    String totalSizeStr = duplicateRow.get(totalSizeIdx);
    long actualSize = Long.parseLong(totalSizeStr.replace(",", ""));

    assertEquals("Total size mismatch", expectedSize, actualSize);
  }

  @Test
  public void testDuplicateStringsDiff() throws IOException {
    TestDump dump = TestDump.getTestDump();
    AhatSnapshot snapshot = dump.getAhatSnapshot();
    assertTrue("Test dump snapshot should be diffed", snapshot.isDiffed());

    StringsHandler handler = new StringsHandler(snapshot);
    MockDoc doc = new MockDoc();

    Query query = new Query(DocString.uri("strings"));
    handler.handle(doc, query);

    boolean hasDeltaHeader = doc.columns.stream().anyMatch(c -> c.contains("Δ") || c.contains("Delta"));
    assertTrue("Columns should include Δ", hasDeltaHeader);
    assertFalse("Rows should not be empty", doc.rows.isEmpty());

    List<String> incRow = findRowForValue(doc.rows, "diff_increased");
    assertNotNull("Row for 'diff_increased' not found", incRow);
    assertEquals("4", getCountValue(incRow.get(1))); // Count = 4
    assertTrue("Δ Count should show +2", incRow.get(2).contains("+2"));

    List<String> decRow = findRowForValue(doc.rows, "diff_decreased");
    assertNotNull("Row for 'diff_decreased' not found", decRow);
    assertEquals("2", getCountValue(decRow.get(1))); // Count = 2
    assertTrue("Δ Count should show -2", decRow.get(2).contains("-2"));

    List<String> newRow = findRowForValue(doc.rows, "diff_new");
    assertNotNull("Row for 'diff_new' not found", newRow);
    assertEquals("3", getCountValue(newRow.get(1))); // Count = 3
    assertTrue("Δ Count for new string should indicate addition",
        newRow.get(2).contains("new"));

    List<String> removedRow = findRowForValue(doc.rows, "diff_removed");
    assertNotNull("Row for 'diff_removed' not found", removedRow);
    assertEquals("0", getCountValue(removedRow.get(1))); // Count = 0
    assertTrue("Δ Count for removed string should indicate deletion",
        removedRow.get(2).contains("-3"));
    assertTrue("Size for removed string should show del",
        removedRow.get(3).contains("del"));
  }

  @Test
  public void testDuplicateStringsNoDiff() throws IOException {
    TestDump dump = TestDump.getTestDump("test-dump.hprof", null, null, Reachability.STRONG);
    AhatSnapshot snapshot = dump.getAhatSnapshot();
    assertFalse("Test dump snapshot should not be diffed", snapshot.isDiffed());

    StringsHandler handler = new StringsHandler(snapshot);
    MockDoc doc = new MockDoc();

    Query query = new Query(DocString.uri("strings"));
    handler.handle(doc, query);

    boolean hasDeltaHeader = doc.columns.stream().anyMatch(c -> c.contains("Δ") || c.contains("Delta"));
    assertFalse("Columns should not include Δ when diffing is disabled", hasDeltaHeader);
    assertFalse("Rows should not be empty", doc.rows.isEmpty());

    List<String> duplicateRow = findRowForValue(doc.rows, "duplicate");
    assertNotNull("Row for 'duplicate' string not found", duplicateRow);
  }

  @Test
  public void testDuplicateStringsInstanceLinkResolution() throws IOException {
    TestDump dump = TestDump.getTestDump();
    AhatSnapshot snapshot = dump.getAhatSnapshot();
    StringsHandler handler = new StringsHandler(snapshot);

    List<DuplicateStringInfo> duplicateInfos = snapshot.getDuplicateStringInfos();
    for (DuplicateStringInfo info : duplicateInfos) {
      if (info.id >= 0) {
        MockDoc doc = new MockDoc();
        Query query = new Query(DocString.uri("strings?id=" + info.id));
        handler.handle(doc, query);
        assertFalse("Rows should not be empty for strings?id=" + info.id, doc.rows.isEmpty());
        // Verify at least one row in the instances table contains the expected string value
        boolean foundStringValue = doc.rows.stream().anyMatch(
            row -> row.stream().anyMatch(cell -> cell.contains(info.stringValue)));
        assertTrue("Instance detail for id " + info.id + " (" + info.stringValue
            + ") should contain expected string value", foundStringValue);
      }
    }
  }

  @Test
  public void testDuplicateStringInfosDiffApi() throws IOException {
    TestDump dump = TestDump.getTestDump();
    AhatSnapshot snapshot = dump.getAhatSnapshot();
    assertTrue("Test dump snapshot should be diffed", snapshot.isDiffed());

    List<DuplicateStringInfo> infos = snapshot.getDuplicateStringInfos();
    assertFalse("DuplicateStringInfo list should not be empty", infos.isEmpty());

    // 1. Matched string with increased count (target count = 4, baseline count = 2)
    DuplicateStringInfo incInfo = findInfoForValue(infos, "diff_increased");
    assertNotNull("DuplicateStringInfo for 'diff_increased' not found", incInfo);
    assertFalse(incInfo.isPlaceHolder());
    assertEquals(4, incInfo.getCount());
    assertEquals(2, incInfo.getBaseline().getCount());

    // 2. Matched string with decreased count (target count = 2, baseline count = 4)
    DuplicateStringInfo decInfo = findInfoForValue(infos, "diff_decreased");
    assertNotNull("DuplicateStringInfo for 'diff_decreased' not found", decInfo);
    assertFalse(decInfo.isPlaceHolder());
    assertEquals(2, decInfo.getCount());
    assertEquals(4, decInfo.getBaseline().getCount());

    // 3. New string (present in target, baseline is placeholder)
    DuplicateStringInfo newInfo = findInfoForValue(infos, "diff_new");
    assertNotNull("DuplicateStringInfo for 'diff_new' not found", newInfo);
    assertFalse(newInfo.isPlaceHolder());
    assertTrue(newInfo.getBaseline().isPlaceHolder());

    // 4. Removed string (target is placeholder, baseline is present)
    DuplicateStringInfo remInfo = findInfoForValue(infos, "diff_removed");
    assertNotNull("DuplicateStringInfo for 'diff_removed' not found", remInfo);
    assertTrue(remInfo.isPlaceHolder());
    assertFalse(remInfo.getBaseline().isPlaceHolder());
  }

  private static DuplicateStringInfo findInfoForValue(List<DuplicateStringInfo> infos, String value) {
    for (DuplicateStringInfo info : infos) {
      if (info.stringValue.contains(value)) {
        return info;
      }
    }
    return null;
  }

  private static List<String> findRowForValue(List<List<String>> rows, String value) {
    for (List<String> row : rows) {
      String valCol = row.get(row.size() - 1);
      if (valCol.contains(value)) {
        return row;
      }
    }
    return null;
  }

  private static String getCountValue(String countCellHtml) {
    // Strips HTML tags if linked (e.g. <a href="...">4</a> -> 4)
    return countCellHtml.replaceAll("<[^>]*>", "").trim();
  }
}
