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

package com.android.ahat.heapdump;

import java.util.ArrayList;
import java.util.Collections;
import java.util.HashMap;
import java.util.HashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;

/**
 * Summary information about a group of duplicate strings in a heap dump.
 */
public class DuplicateStringInfo implements Diffable<DuplicateStringInfo> {
  /**
   * An identifier for this duplicate string group, matching its index in the list.
   */
  public final int id;

  /**
   * The heap where these duplicate strings were found.
   */
  public final AhatHeap heap;

  /**
   * The string value content.
   */
  public final String stringValue;

  /**
   * Total shallow size of instances in this duplicate string group in current snapshot.
   */
  public final Size totalSize;

  /**
   * The list of duplicate string instances in this group.
   */
  public final List<AhatInstance> instances;

  private DuplicateStringInfo mBaseline;
  private final boolean mIsPlaceholder;

  /**
   * Returns the number of duplicate string instances in the current snapshot.
   *
   * @return count of instances
   */
  public int getCount() {
    int count = 0;
    for (AhatInstance inst : instances) {
      if (!inst.isPlaceHolder()) {
        count++;
      }
    }
    return count;
  }

  // To calculate the total size of a group of duplicate strings, we sum the shallow size
  // of each String instance and the shallow size of its underlying 'value' array. We use a
  // HashSet to ensure each object is only counted once, which is important if multiple String
  // instances share the same 'value' array.
  private static Size calculateTotalSize(List<AhatInstance> instances) {
    if (instances.isEmpty()) {
      return Size.ZERO;
    }
    Set<AhatInstance> counted = new HashSet<>();
    Size size = Size.ZERO;
    for (AhatInstance inst : instances) {
      if (inst != null && counted.add(inst)) {
        size = size.plus(inst.getSize());
        AhatInstance valueArray = inst.getRefField("value");
        if (valueArray != null && counted.add(valueArray)) {
          size = size.plus(valueArray.getSize());
        }
      }
    }
    return size;
  }

  /**
   * Constructs a single-snapshot DuplicateStringInfo instance.
   *
   * @param id unique ID of this group
   * @param heap heap where these duplicate strings were found
   * @param stringValue string content
   * @param instances list of string instances in this group
   */
  private DuplicateStringInfo(int id, AhatHeap heap, String stringValue,
      List<AhatInstance> instances) {
    this.id = id;
    this.heap = heap;
    this.stringValue = stringValue;
    this.instances = instances;
    this.totalSize = calculateTotalSize(instances);
    this.mBaseline = this;
    this.mIsPlaceholder = false;
  }

  /**
   * Constructs a placeholder DuplicateStringInfo instance for diffing.
   */
  private DuplicateStringInfo(int id, AhatHeap heap, List<AhatInstance> instances,
      DuplicateStringInfo baseline) {
    this.id = id;
    this.heap = heap;
    this.stringValue = baseline.stringValue;
    this.instances = instances;
    this.totalSize = Size.ZERO;
    this.mBaseline = baseline;
    this.mIsPlaceholder = true;
  }

  /**
   * Constructs a placeholder DuplicateStringInfo instance for diffing.
   *
   * @param id unique ID of this group
   * @param heap corresponding AhatHeap in the current snapshot
   * @param baseline baseline DuplicateStringInfo reference
   * @return placeholder DuplicateStringInfo instance
   */
  static DuplicateStringInfo newPlaceHolder(
      int id, AhatHeap heap, DuplicateStringInfo baseline) {
    List<AhatInstance> placeholders = new ArrayList<>(baseline.instances.size());
    for (AhatInstance baseInst : baseline.instances) {
      placeholders.add(baseInst.getBaseline());
    }
    return new DuplicateStringInfo(id, heap, placeholders, baseline);
  }

  /**
   * Computes DuplicateStringInfo objects for duplicate strings in a single snapshot.
   *
   * @param instances all instances in the snapshot
   * @param retained reachability filter
   * @return list of DuplicateStringInfo instances
   */
  static List<DuplicateStringInfo> findDuplicateStrings(
      Iterable<AhatInstance> instances,
      Reachability retained) {
    Map<String, Map<String, List<AhatInstance>>> strings = new HashMap<>();
    for (AhatInstance inst : instances) {

      if (inst == null
          || !inst.isInstanceOfClass("java.lang.String")
          || (retained != null && !inst.getReachability().notWeakerThan(retained))) {
        continue;
      }

      String stringValue = inst.asString();
      if (stringValue == null) {
        continue;
      }

      Map<String, List<AhatInstance>> stringHeapMap =
          strings.computeIfAbsent(stringValue, k -> new HashMap<>());
      String heapName = inst.getHeap().getName();
      List<AhatInstance> stringList =
          stringHeapMap.computeIfAbsent(heapName, k -> new ArrayList<>());
      stringList.add(inst);
    }

    List<DuplicateStringInfo> result = new ArrayList<>();
    int id = 0;
    for (Map<String, List<AhatInstance>> heapMap : strings.values()) {
      for (List<AhatInstance> list : heapMap.values()) {
        if (list.size() > 1) {
          AhatInstance first = list.get(0);
          result.add(new DuplicateStringInfo(id++, first.getHeap(), first.asString(), list));
        }
      }
    }
    return result;
  }


  void setBaseline(DuplicateStringInfo baseline) {
    this.mBaseline = baseline;
  }

  @Override
  public DuplicateStringInfo getBaseline() {
    return mBaseline;
  }

  @Override
  public boolean isPlaceHolder() {
    return mIsPlaceholder;
  }
}
