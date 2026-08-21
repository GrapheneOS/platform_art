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

import com.android.ahat.heapdump.AhatInstance;
import com.android.ahat.heapdump.AhatSnapshot;
import com.android.ahat.heapdump.DuplicateStringInfo;
import com.android.ahat.heapdump.Reachability;
import com.android.ahat.heapdump.Reference;
import com.android.ahat.heapdump.Size;
import com.android.ahat.heapdump.Sort;
import java.io.IOException;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.List;
import java.util.Queue;

class StringsHandler implements AhatHandler {
  private static final String STRINGS_ID = "strings";

  private AhatSnapshot mSnapshot;

  public StringsHandler(AhatSnapshot snapshot) {
    mSnapshot = snapshot;
  }

  @Override
  public void handle(Doc doc, Query query) throws IOException {
    int id = query.getInt("id", -1);
    List<DuplicateStringInfo> duplicateInfos = mSnapshot.getDuplicateStringInfos();
    DuplicateStringInfo info = null;
    if (id >= 0 && duplicateInfos != null) {
      for (DuplicateStringInfo item : duplicateInfos) {
        if (item.id == id) {
          info = item;
          break;
        }
      }
    }

    if (info != null) {
      printStringInstances(doc, query, info);
    } else {
      doc.title("Strings");

      doc.section("Duplicate Strings");
      printDuplicateStrings(doc, query);

      doc.section("All Strings");
      doc.println(DocString.link(
          DocString.uri("objects?class=java.lang.String"),
          DocString.text("All Strings")));
    }
  }

  private void printDuplicateStrings(Doc doc, Query query) {
    boolean showDiff = mSnapshot.isDiffed();
    List<DuplicateStringInfo> duplicateInfos =
        new ArrayList<>(mSnapshot.getDuplicateStringInfos());

    if (duplicateInfos.isEmpty()) {
      doc.println(DocString.text("(no duplicates)"));
      return;
    }

    Comparator<DuplicateStringInfo> lengthCompare =
        Comparator.comparingInt(i -> i.stringValue.length());

    Comparator<DuplicateStringInfo> countCompare =
        Comparator.comparingInt(i -> i.getCount());

    Comparator<DuplicateStringInfo> countDeltaCompare =
        Comparator.comparingInt(i -> i.getCount() - i.getBaseline().getCount());

    Comparator<DuplicateStringInfo> totalSizeCompare =
        Comparator.comparing(i -> i.totalSize);

    Comparator<DuplicateStringInfo> totalSizeDeltaCompare =
        Comparator.comparingLong(i -> i.totalSize.getSize() - i.getBaseline().totalSize.getSize());

    Comparator<DuplicateStringInfo> heapCompare = (a, b) ->
        Sort.DEFAULT_HEAP_COMPARE.compare(a.heap, b.heap);

    Comparator<DuplicateStringInfo> defaultSorting = showDiff
        ? Sort.withPriority(heapCompare, totalSizeDeltaCompare.reversed())
        : Sort.withPriority(heapCompare, totalSizeCompare.reversed());

    Sorter<DuplicateStringInfo> sorter = new Sorter<DuplicateStringInfo>(query, defaultSorting);
    sorter.addKey("len", lengthCompare);
    sorter.addKey("count", countCompare);
    sorter.addKey("count.delta", countDeltaCompare);
    sorter.addKey("total", totalSizeCompare);
    sorter.addKey("total.delta", totalSizeDeltaCompare);
    sorter.addKey("heap", heapCompare);
    sorter.sort(duplicateInfos);

    SubsetSelector<DuplicateStringInfo> selector =
        new SubsetSelector<>(query, STRINGS_ID, duplicateInfos);

    doc.table(
        new Column(sorter.link("len", "Length"), Column.Align.RIGHT),
        new Column(sorter.link("count", "Count"), Column.Align.RIGHT),
        new Column(sorter.link("count.delta", "Δ"), Column.Align.RIGHT, showDiff),
        new Column(sorter.link("total", "Total Size"), Column.Align.RIGHT),
        new Column(sorter.link("total.delta", "Δ"), Column.Align.RIGHT, showDiff),
        new Column(sorter.link("heap", "Heap"), Column.Align.LEFT),
        new Column("Value", Column.Align.LEFT));

    for (DuplicateStringInfo info : selector.selected()) {
      DocString countStr = DocString.link(
          DocString.formattedUri("strings?id=%d", info.id),
          DocString.format("%,d", info.getCount()));

      DuplicateStringInfo baseInfo = info.getBaseline();
      doc.row(
          DocString.format("%,d", info.stringValue.length()),
          countStr,
          DocString.delta(info.isPlaceHolder(), baseInfo.isPlaceHolder(), info.getCount(), baseInfo.getCount()),
          DocString.size(info.totalSize.getSize(), info.isPlaceHolder()),
          DocString.delta(info.isPlaceHolder(), baseInfo.isPlaceHolder(),
              info.totalSize.getSize(), baseInfo.totalSize.getSize()),
          DocString.text(info.heap.getName()),
          Summarizer.summarizeString(info.stringValue));
    }
    doc.end();
    selector.render(doc);
  }


  private void printStringInstances(Doc doc, Query query, DuplicateStringInfo info) {
    doc.title("Duplicate String Instances");
    doc.description(DocString.text("Value"), DocString.format("%s", info.stringValue));
    doc.end();

    SizeTable.table(doc, mSnapshot.isDiffed(),
        new Column("Heap"),
        new Column("Object"));

    SubsetSelector<AhatInstance> selector = new SubsetSelector<>(query, STRINGS_ID, info.instances);

    for (AhatInstance item : selector.selected()) {
      AhatInstance base = item.getBaseline();
      SizeTable.row(doc,
          item.getTotalRetainedSize(), base.getTotalRetainedSize(),
          DocString.text(item.getHeap().getName()),
          Summarizer.summarize(item));
    }
    SizeTable.end(doc);
    selector.render(doc);
  }
}
