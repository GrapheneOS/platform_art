/*
 * Copyright (C) 2012 The Android Open Source Project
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

#ifndef ART_RUNTIME_GC_ACCOUNTING_HEAP_BITMAP_H_
#define ART_RUNTIME_GC_ACCOUNTING_HEAP_BITMAP_H_

#include <android-base/logging.h>

#include "base/allocator.h"
#include "base/locks.h"
#include "base/macros.h"
#include "space_bitmap.h"

namespace art HIDDEN {
namespace gc {

class Heap;

namespace collector {
class ConcurrentCopying;
}  // namespace collector

namespace accounting {

// High-level locking documentation:
//
// Locks::heap_bitmap_lock_'s purpose is to ensure that operations which span
// across multiple heap bitmaps can be done without concurrent updates to the
// set of bitmaps. One such operation is Heap::VisitObjects.
//
// Individual bit modifications within the underlying space bitmaps (e.g. Set,
// Clear) do not rely on the `heap_bitmap_lock_` for safety against other bit
// modifications in the same bitmap, as these operations are performed atomically.
//
// Operations like Bind/Unbind/Swap bitmaps are done with heap_bitmap_lock_
// exclusively acquired. These operations are always done by GC. A
// concurrent Heap::VisitObjects works correctly by acquiring heap_bitmap_lock_
// in shared-mode when visiting live heap bitmaps. Please note that live bitmap
// bits are never updated by GC (others anyway can't do it) concurrently. GC
// updates mark bitmap during Sweep and then swaps with heap_bitmap_lock_
// exclusively acquired.
//
// OTOH, AddSpace() and RemoveSpace() are the only operations that require
// heap_bitmap_lock_ to be exclusively acquired and are done by non-GC threads.
// But acquiring the lock exclusively isn't sufficient in this case as the GC,
// which accesses these bitmaps, is forced to release and re-acquire the lock
// several times. Therefore, these operations are performed within GC critical
// section.
//
// Although we don't assert it, but we must be holding mutator-lock whenever
// heap-bitmap is accessed as its intended purpose is to access the heap. The
// GC-thread always works under mutator_lock_. The non-GC uses are
// Heap::VisitObjects and AddSpace/RemoveSpace, both of which are also done
// under mutator_lock.
class HeapBitmap {
 public:
  bool Test(const mirror::Object* obj) REQUIRES_SHARED(Locks::heap_bitmap_lock_);
  void Clear(const mirror::Object* obj) REQUIRES_SHARED(Locks::heap_bitmap_lock_);
  template <typename LargeObjectSetVisitor>
  bool Set(const mirror::Object* obj, const LargeObjectSetVisitor& visitor)
      REQUIRES_SHARED(Locks::mutator_lock_, Locks::heap_bitmap_lock_) ALWAYS_INLINE;
  template <typename LargeObjectSetVisitor>
  bool AtomicTestAndSet(const mirror::Object* obj, const LargeObjectSetVisitor& visitor)
      REQUIRES_SHARED(Locks::mutator_lock_, Locks::heap_bitmap_lock_) ALWAYS_INLINE;
  ContinuousSpaceBitmap* GetContinuousSpaceBitmap(const mirror::Object* obj) const
      REQUIRES_SHARED(Locks::heap_bitmap_lock_);
  LargeObjectBitmap* GetLargeObjectBitmap(const mirror::Object* obj) const
      REQUIRES_SHARED(Locks::heap_bitmap_lock_);

  template <typename Visitor>
  ALWAYS_INLINE void Visit(Visitor&& visitor)
      REQUIRES_SHARED(Locks::mutator_lock_, Locks::heap_bitmap_lock_);

  explicit HeapBitmap(Heap* heap) : heap_(heap) {}

 private:
  const Heap* const heap_;

  void AddContinuousSpaceBitmap(ContinuousSpaceBitmap* bitmap) REQUIRES(Locks::heap_bitmap_lock_);
  void RemoveContinuousSpaceBitmap(ContinuousSpaceBitmap* bitmap)
      REQUIRES(Locks::heap_bitmap_lock_);
  void AddLargeObjectBitmap(LargeObjectBitmap* bitmap) REQUIRES(Locks::heap_bitmap_lock_);
  void RemoveLargeObjectBitmap(LargeObjectBitmap* bitmap) REQUIRES(Locks::heap_bitmap_lock_);

  // Bitmaps covering continuous spaces.
  std::vector<ContinuousSpaceBitmap*,
              TrackingAllocator<ContinuousSpaceBitmap*, kAllocatorTagHeapBitmap>>
      continuous_space_bitmaps_ GUARDED_BY(Locks::heap_bitmap_lock_);

  // Sets covering discontinuous spaces.
  std::vector<LargeObjectBitmap*, TrackingAllocator<LargeObjectBitmap*, kAllocatorTagHeapBitmapLOS>>
      large_object_bitmaps_ GUARDED_BY(Locks::heap_bitmap_lock_);

  friend class art::gc::Heap;
  friend class art::gc::collector::ConcurrentCopying;
};

}  // namespace accounting
}  // namespace gc
}  // namespace art

#endif  // ART_RUNTIME_GC_ACCOUNTING_HEAP_BITMAP_H_
