/*
 * Copyright (C) 2011 The Android Open Source Project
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

#ifndef ART_RUNTIME_OAT_IMAGE_H_
#define ART_RUNTIME_OAT_IMAGE_H_

#include <string.h>

#include "base/array_ref.h"
#include "base/file_utils.h"
#include "base/macros.h"
#include "base/os.h"
#include "base/pointer_size.h"
#include "base/unix_file/fd_file.h"
#include "mirror/object.h"
#include "runtime_globals.h"

namespace art HIDDEN {

class ArtField;
class ArtMethod;

namespace gc {
namespace accounting {
template <size_t kAlignment>
class SpaceBitmap;
using ContinuousSpaceBitmap = SpaceBitmap<kObjectAlignment>;
}  // namespace accounting
}  // namespace gc

namespace linker {
class ImageWriter;
}  // namespace linker

struct ProcessTocEntry;

class ObjectVisitor {
 public:
  virtual ~ObjectVisitor() {}

  virtual void Visit(mirror::Object* object) = 0;
};

class PACKED(4) ImageSection {
 public:
  ImageSection() : offset_(0), size_(0) { }
  ImageSection(uint32_t offset, uint32_t size) : offset_(offset), size_(size) { }
  ImageSection(const ImageSection& section) = default;
  ImageSection& operator=(const ImageSection& section) = default;

  uint32_t Offset() const {
    return offset_;
  }

  uint32_t Size() const {
    return size_;
  }

  uint32_t End() const {
    return Offset() + Size();
  }

  bool Contains(uint64_t offset) const {
    return offset - offset_ < size_;
  }

 private:
  uint32_t offset_;
  uint32_t size_;
};

// Global header of image files written by ImageWriter, read and validated by ImageSpace.
// In the multi-process / partitioned image architecture, a single .art file begins with
// one GlobalImageHeader, followed by the app image slices (each containing a local
// ImageHeader, sections, and payload).
// Packed to object alignment (8 bytes) so that the local ImageHeader following
// directly after GlobalImageHeader starts at an object-aligned address.
static_assert(kObjectAlignment == 8, "Alignment check");

class PACKED(8) GlobalImageHeader {
 public:
  enum class ImageType : uint32_t {
    kBootImage,
    kBootImageExtension,
    kAppImage,
    kRuntimeImage,
  };

  GlobalImageHeader() {}
  EXPORT GlobalImageHeader(uint32_t image_reservation_size,
                           uint32_t component_count,
                           uint32_t image_begin,
                           uint32_t image_checksum,
                           uint32_t oat_checksum,
                           uint32_t oat_file_begin,
                           uint32_t oat_data_begin,
                           uint32_t oat_data_end,
                           uint32_t oat_file_end,
                           uint32_t boot_image_begin,
                           uint32_t boot_image_size,
                           uint32_t boot_image_component_count,
                           uint32_t boot_image_checksum,
                           uint32_t process_count,
                           uint32_t process_metadata_section_offset,
                           ImageType image_type);

  EXPORT bool IsValid() const;
  EXPORT const char* GetMagic() const;

  void RelocateImageReferences(int64_t delta);
  void RelocateBootImageReferences(int64_t delta);
  EXPORT bool IsAppImage() const;
  EXPORT bool IsRuntimeImage() const;
  EXPORT uint32_t GetImageSpaceCount() const;

  enum ImageMethod {
    kResolutionMethod,
    kImtConflictMethod,
    kImtUnimplementedMethod,
    kSaveAllCalleeSavesMethod,
    kSaveRefsOnlyMethod,
    kSaveRefsAndArgsMethod,
    kSaveEverythingMethod,
    kSaveEverythingMethodForClinit,
    kSaveEverythingMethodForSuspendCheck,
    kImageMethodsCount,  // Number of elements in enum.
  };

  EXPORT ArtMethod* GetImageMethod(ImageMethod index) const;
  void SetImageMethod(ImageMethod index, ArtMethod* method);
  uint64_t* GetImageMethodAddress(size_t index) {
    DCHECK_LT(index, kImageMethodsCount);
    return &image_methods_[index];
  }

  uint32_t GetImageReservationSize() const { return image_reservation_size_; }
  uint32_t GetComponentCount() const { return component_count_; }
  uint8_t* GetImageBegin() const { return reinterpret_cast<uint8_t*>(image_begin_); }
  uint32_t GetImageChecksum() const { return image_checksum_; }
  void SetImageChecksum(uint32_t image_checksum) { image_checksum_ = image_checksum; }
  uint32_t GetOatChecksum() const { return oat_checksum_; }
  void SetOatChecksum(uint32_t oat_checksum) { oat_checksum_ = oat_checksum; }
  // Expected oat file location when the image was created. Actual location may differ for app
  // images.
  uint8_t* GetOatFileBegin() const { return reinterpret_cast<uint8_t*>(oat_file_begin_); }
  uint8_t* GetOatDataBegin() const { return reinterpret_cast<uint8_t*>(oat_data_begin_); }
  uint8_t* GetOatDataEnd() const { return reinterpret_cast<uint8_t*>(oat_data_end_); }
  uint8_t* GetOatFileEnd() const { return reinterpret_cast<uint8_t*>(oat_file_end_); }
  uint32_t GetBootImageBegin() const { return boot_image_begin_; }
  uint32_t GetBootImageSize() const { return boot_image_size_; }
  uint32_t GetBootImageComponentCount() const { return boot_image_component_count_; }
  uint32_t GetBootImageChecksum() const { return boot_image_checksum_; }
  uint32_t GetProcessCount() const { return process_count_; }
  uint32_t GetProcessMetadataSectionOffset() const { return process_metadata_section_offset_; }
  void SetProcessMetadataSectionOffset(uint32_t offset) {
    process_metadata_section_offset_ = offset;
  }

  void SetImageReservationSize(uint32_t size) { image_reservation_size_ = size; }
  void SetComponentCount(uint32_t count) { component_count_ = count; }
  void SetImageBegin(uint32_t begin) { image_begin_ = begin; }
  void SetOatFileBegin(uint32_t begin) { oat_file_begin_ = begin; }
  void SetOatDataBegin(uint32_t begin) { oat_data_begin_ = begin; }
  void SetOatDataEnd(uint32_t end) { oat_data_end_ = end; }
  void SetOatFileEnd(uint32_t end) { oat_file_end_ = end; }
  void SetBootImageBegin(uint32_t begin) { boot_image_begin_ = begin; }
  void SetBootImageSize(uint32_t size) { boot_image_size_ = size; }
  void SetBootImageComponentCount(uint32_t count) { boot_image_component_count_ = count; }
  void SetBootImageChecksum(uint32_t checksum) { boot_image_checksum_ = checksum; }
  void SetProcessCount(uint32_t count) { process_count_ = count; }
  void SetImageType(ImageType type) { image_type_ = type; }
  ImageType GetImageType() const { return image_type_; }

  // Writes the container metadata (process table of contents, GC bitmaps, and GlobalImageHeader)
  // to `image_file`.
  EXPORT bool WriteGlobalContainerMetadata(
      File* image_file,
      ArrayRef<ProcessTocEntry> process_metadata_entries,
      ArrayRef<const gc::accounting::ContinuousSpaceBitmap> gc_bitmaps,
      /*out*/ std::string* error_msg);

  EXPORT void SetMagicAndVersion();

 private:
  static constexpr uint8_t kImageMagic[4] = {'a', 'r', 't', '\n'};
  static constexpr uint8_t kImageVersion[4] = {'1', '2', '0', '\0'};

  uint8_t magic_[4];
  uint8_t version_[4];
  // The total memory reservation size for the image.
  // For boot images/extensions, the primary image reserves space for all image and oat files;
  // Set to 0 for secondary images and app images.
  uint32_t image_reservation_size_ = 0u;

  // The number of components (jar files contributing to the image).
  // For boot image or boot image extension, the primary image stores the total number
  // of components, secondary images have this set to 0. App images have 1 component.
  // The component count usually matches the total number of images (one image per component), but
  // if multiple components are compiled with --single-image there will only be 1 image associated
  // with those components.
  uint32_t component_count_ = 0u;

  // Required base address for mapping the image.
  uint32_t image_begin_ = 0u;

  // Image file checksum (calculated with the checksum field set to 0).
  uint32_t image_checksum_ = 0u;

  // Checksum of the oat file we link to for load time consistency check.
  uint32_t oat_checksum_ = 0u;

  // Start address for oat file. Will be before oat_data_begin_ for .so files.
  uint32_t oat_file_begin_ = 0u;

  // Required oat address expected by image Method::GetCode() pointers.
  uint32_t oat_data_begin_ = 0u;

  // End of oat data address range for this image file.
  uint32_t oat_data_end_ = 0u;

  // End of oat file address range. will be after oat_data_end_ for
  // .so files. Used for positioning following alloc spaces.
  uint32_t oat_file_end_ = 0u;

  // Boot image begin and end (only applies to boot image extension and app image headers).
  uint32_t boot_image_begin_ = 0u;
  uint32_t boot_image_size_ = 0u;  // Includes heap (*.art) and code (.oat).

  // Number of boot image components that this image depends on and their composite checksum
  // (only applies to boot image extension and app image headers).
  uint32_t boot_image_component_count_ = 0u;
  uint32_t boot_image_checksum_ = 0u;

  // Number of processes with recorded images in this multi process image file.
  uint32_t process_count_ = 0u;

  // Offset into the file where the process metadata section starts.
  uint32_t process_metadata_section_offset_ = 0u;

  // The type of the image (boot, boot extension, runtime or app image).
  ImageType image_type_ = ImageType::kBootImage;

  uint64_t image_methods_[kImageMethodsCount] = {};
};
// Forward Declaration because of circular dependency with ImageHeader
class ProcessMetadata;

// Local header describing a specific image slice (such as a per-process partition
// or space) within an .art file. Each partition has its own localized sections, roots,
// and storage/compression mode.
// Packed to object alignment (8 bytes) since the first object (kSectionObjects) follows
// directly after this local header.
class PACKED(8) ImageHeader {
 public:
  enum StorageMode : uint32_t {
    kStorageModeUncompressed,
    kStorageModeLZ4,
    kStorageModeLZ4HC,
    kStorageModeCount,  // Number of elements in enum.
  };
  static constexpr StorageMode kDefaultStorageMode = kStorageModeUncompressed;

  // Solid block of the image. May be compressed or uncompressed.
  class PACKED(4) Block final {
   public:
    Block(StorageMode storage_mode,
          uint32_t data_offset,
          uint32_t data_size,
          uint32_t image_offset,
          uint32_t image_size)
        : storage_mode_(storage_mode),
          data_offset_(data_offset),
          data_size_(data_size),
          image_offset_(image_offset),
          image_size_(image_size) {}

    bool Decompress(uint8_t* out_ptr, const uint8_t* in_ptr, std::string* error_msg) const;

    StorageMode GetStorageMode() const {
      return storage_mode_;
    }

    uint32_t GetDataSize() const {
      return data_size_;
    }

    uint32_t GetImageSize() const {
      return image_size_;
    }

    uint32_t GetDataOffset() const { return data_offset_; }

   private:
    // Storage method for the image, the image may be compressed.
    StorageMode storage_mode_ = kDefaultStorageMode;

    // Compressed offset and size.
    uint32_t data_offset_ = 0u;
    uint32_t data_size_ = 0u;

    // Image offset and size (decompressed or mapped location).
    uint32_t image_offset_ = 0u;
    uint32_t image_size_ = 0u;
  };

  ImageHeader() {}
  EXPORT ImageHeader(uint32_t image_size,
                     ImageSection* sections,
                     uint32_t image_roots,
                     PointerSize pointer_size);

  size_t GetImageSize() const {
    return image_size_;
  }

  uint8_t* GetImageBegin() const {
    return reinterpret_cast<uint8_t*>(const_cast<ImageHeader*>(this));
  }

  EXPORT PointerSize GetPointerSize() const;

  static std::string GetOatLocationFromImageLocation(const std::string& image) {
    return ReplaceFileExtension(image, kOatExtension);
  }

  static std::string GetVdexLocationFromImageLocation(const std::string& image) {
    return ReplaceFileExtension(image, kVdexExtension);
  }

  enum ImageRoot {
    kDexCaches,
    kClassRoots,
    kSpecialRoots,                    // Different for boot image and app image, see aliases below.
    kImageRootsMax,

    // Aliases.
    kAppImageClassLoader = kSpecialRoots,   // The class loader used to build the app image.
    kBootImageLiveObjects = kSpecialRoots,  // Array of boot image objects that must be kept live.
    kAppImageOatHeader = kSpecialRoots,     // A byte array containing 1) a fake OatHeader to check
                                            // if the image can be loaded against the current
                                            // runtime, and 2) the dex checksums.
  };

  enum BootImageLiveObjects {
    kOomeWhenThrowingException,       // Pre-allocated OOME when throwing exception.
    kOomeWhenThrowingOome,            // Pre-allocated OOME when throwing OOME.
    kOomeWhenHandlingStackOverflow,   // Pre-allocated OOME when handling StackOverflowError.
    kNoClassDefFoundError,            // Pre-allocated NoClassDefFoundError.
    kClearedJniWeakSentinel,          // Pre-allocated sentinel for cleared weak JNI references.
    kIntrinsicObjectsStart
  };

  /*
   * This describes the number and ordering of sections inside of Boot
   * and App Images.  It is very important that changes to this struct
   * are reflected in the compiler and loader.
   *
   * See:
   *   - ImageWriter::ImageInfo::CreateImageSections()
   *   - ImageWriter::Write()
   *   - ImageWriter::AllocMemory()
   */
  enum ImageSections {
    kSectionObjects,
    kSectionArtFields,
    kSectionArtMethods,
    kSectionImTables,
    kSectionIMTConflictTables,
    kSectionRuntimeMethods,
    kSectionJniStubMethods,
    kSectionInternedStrings,
    kSectionClassTable,
    kSectionStringReferenceOffsets,
    kSectionDexCacheArrays,
    kSectionMetadata,
    kSectionImageBitmap,
    kSectionCount,  // Number of elements in enum.
  };

  static size_t NumberOfImageRoots([[maybe_unused]] bool app_image) {
    // At the moment, boot image and app image have the same number of roots,
    // though the meaning of the kSpecialRoots is different.
    return kImageRootsMax;
  }

  EXPORT static const char* GetImageSectionName(ImageSections index);

  ImageSection& GetImageSection(ImageSections index) {
    DCHECK_LT(static_cast<size_t>(index), kSectionCount);
    return sections_[index];
  }

  const ImageSection& GetImageSection(ImageSections index) const {
    DCHECK_LT(static_cast<size_t>(index), kSectionCount);
    return sections_[index];
  }

  const ImageSection& GetObjectsSection() const {
    return GetImageSection(kSectionObjects);
  }

  const ImageSection& GetFieldsSection() const {
    return GetImageSection(ImageHeader::kSectionArtFields);
  }

  const ImageSection& GetMethodsSection() const {
    return GetImageSection(kSectionArtMethods);
  }

  const ImageSection& GetRuntimeMethodsSection() const {
    return GetImageSection(kSectionRuntimeMethods);
  }

  const ImageSection& GetImTablesSection() const {
    return GetImageSection(kSectionImTables);
  }

  const ImageSection& GetIMTConflictTablesSection() const {
    return GetImageSection(kSectionIMTConflictTables);
  }

  const ImageSection& GetInternedStringsSection() const {
    return GetImageSection(kSectionInternedStrings);
  }

  const ImageSection& GetClassTableSection() const {
    return GetImageSection(kSectionClassTable);
  }

  const ImageSection& GetImageStringReferenceOffsetsSection() const {
    return GetImageSection(kSectionStringReferenceOffsets);
  }

  const ImageSection& GetMetadataSection() const {
    return GetImageSection(kSectionMetadata);
  }

  const ImageSection& GetJniStubMethodsSection() const {
    return GetImageSection(kSectionJniStubMethods);
  }

  const ImageSection& GetImageBitmapSection() const {
    return GetImageSection(kSectionImageBitmap);
  }

  template <ReadBarrierOption kReadBarrierOption = kWithReadBarrier>
  ObjPtr<mirror::Object> GetImageRoot(ImageRoot image_root) const
      REQUIRES_SHARED(Locks::mutator_lock_);

  template <ReadBarrierOption kReadBarrierOption = kWithReadBarrier>
  ObjPtr<mirror::ObjectArray<mirror::Object>> GetImageRoots() const
      REQUIRES_SHARED(Locks::mutator_lock_);

  void RelocateImageReferences(int64_t delta);
  // Visit mirror::Objects in the section starting at base.
  // TODO: Delete base parameter if it is always equal to GetImageBegin.
  EXPORT void VisitObjects(ObjectVisitor* visitor, uint8_t* base, PointerSize pointer_size) const
      REQUIRES_SHARED(Locks::mutator_lock_);

  // Visit ArtMethods in the section starting at base. Includes runtime methods.
  // TODO: Delete base parameter if it is always equal to GetImageBegin.
  // NO_THREAD_SAFETY_ANALYSIS for template visitor pattern.
  template <typename Visitor>
  void VisitPackedArtMethods(const Visitor& visitor,
                             uint8_t* base,
                             PointerSize pointer_size) const NO_THREAD_SAFETY_ANALYSIS;

  // Visit ArtMethods in the section starting at base.
  // TODO: Delete base parameter if it is always equal to GetImageBegin.
  // NO_THREAD_SAFETY_ANALYSIS for template visitor pattern.
  template <typename Visitor>
  void VisitPackedArtFields(const Visitor& visitor, uint8_t* base) const NO_THREAD_SAFETY_ANALYSIS;

  template <typename Visitor>
  void VisitPackedImTables(const Visitor& visitor,
                           uint8_t* base,
                           PointerSize pointer_size) const;

  template <typename Visitor>
  void VisitPackedImtConflictTables(const Visitor& visitor,
                                    uint8_t* base,
                                    PointerSize pointer_size) const;

  template <bool kUpdate = false, typename Visitor>
  void VisitJniStubMethods(const Visitor& visitor,
                           uint8_t* base,
                           PointerSize pointer_size) const REQUIRES_SHARED(Locks::mutator_lock_);

  // Helper for writing `data` into `image_file` starting at `file_offset`,
  // following the information stored in this header and passed as arguments.
  //
  // If `out_process_metadata` is non-null, it is populated with metadata describing this
  // image slice within a multi-image or multi-process container (e.g., file offsets and sizes
  // of the compressed block metadata, image data, and GC bitmap).
  //
  // If `update_checksum` is true, computes the Adler-32 checksum of the header and image
  // payload and updates `out_image_checksum`.
  EXPORT bool WriteData(File* image_file,
                        const uint8_t* data,
                        const uint8_t* bitmap_data,
                        ImageHeader::StorageMode image_storage_mode,
                        uint32_t max_image_block_size,
                        bool update_checksum,
                        uint32_t file_offset,
                        ProcessMetadata* out_process_metadata,
                        uint32_t* out_image_checksum,
                        std::string* error_msg);

 private:
  // Image size, not page aligned.
  uint32_t image_size_ = 0u;

  // Absolute address of an Object[] of objects needed to reinitialize from an image.
  uint32_t image_roots_ = 0u;

  // Pointer size, this affects the size of the ArtMethods.
  PointerSize pointer_size_;

  // Image section sizes/offsets correspond to the uncompressed form.
  ImageSection sections_[kSectionCount];

  // Image methods, may be inside of the boot image for app images.

  friend class RuntimeImageHelper;
};

// Describes the layout and file offsets of a single process's image slice within a
// multi-process .art file.
// Packed to 4 bytes to ensure the memory layout exactly matches the disk format,
// since this struct is read and written directly from/to the file via raw I/O.
class PACKED(4) ProcessMetadata {
 public:
  // Wildcard / default process name used for single-process images or when matching any slice.
  static constexpr const char* kWildcardProcessName = "*";

  ProcessMetadata() {}
  ProcessMetadata(uint32_t image_offset,
                  uint32_t blocks_offset,
                  uint32_t blocks_count,
                  uint32_t data_size,
                  uint32_t bitmap_offset,
                  uint32_t bitmap_size)
      : image_offset_(image_offset),
        blocks_offset_(blocks_offset),
        blocks_count_(blocks_count),
        data_size_(data_size),
        bitmap_offset_(bitmap_offset),
        bitmap_size_(bitmap_size) {}

  uint32_t GetImageOffset() const { return image_offset_; }
  uint32_t GetBlocksOffset() const { return blocks_offset_; }
  uint32_t GetBlocksCount() const { return blocks_count_; }
  bool HasCompressedBlock() const { return blocks_count_ != 0u; }
  uint32_t GetDataSize() const { return data_size_; }
  uint32_t GetBitmapOffset() const { return bitmap_offset_; }
  uint32_t GetBitmapSize() const { return bitmap_size_; }
  void SetBitmapOffset(uint32_t offset) { bitmap_offset_ = offset; }
  void SetBitmapSize(uint32_t size) { bitmap_size_ = size; }
  void SetImageOffset(uint32_t offset) { image_offset_ = offset; }
  void SetBlocksOffset(uint32_t offset) { blocks_offset_ = offset; }
  void SetBlocksCount(uint32_t count) { blocks_count_ = count; }
  void SetDataSize(uint32_t size) { data_size_ = size; }

  // Returns the absolute file offset where this process's sub-image payload ends.
  // This is used by ImageWriter to determine the starting file offset for the next sub-image.
  //
  // - For compressed images (LZ4 / LZ4HC): The payload ends immediately after the block
  //   index table (`blocks_offset_ + blocks_count_ * sizeof(ImageHeader::Block)`).
  // - For uncompressed images: The payload ends immediately after the uncompressed image
  //   data (`image_offset_ + sizeof(ImageHeader) + data_size_`).
  //
  // Note: The GC bitmap is excluded from this offset because dex2oat groups all GC bitmaps
  // at the very end of the container file.
  uint32_t GetPayloadEndOffset() const {
    return HasCompressedBlock() ? (blocks_offset_ + blocks_count_ * sizeof(ImageHeader::Block))
                                : (image_offset_ + sizeof(ImageHeader) + data_size_);
  }

  ArrayRef<const ImageHeader::Block> GetBlocks(const uint8_t* temp_map_begin,
                                               size_t temp_map_size) const {
    // Validate that blocks_offset_ is at or after image_offset_ to avoid integer underflow
    // when computing the buffer-relative offset (temp_map is mapped starting at image_offset_).
    if (blocks_offset_ < image_offset_) {
      return ArrayRef<const ImageHeader::Block>();
    }
    const size_t rel_offset = blocks_offset_ - image_offset_;
    // 1) Ensure the start of the blocks array (rel_offset) lies within the mapped buffer.
    // 2) Validate that blocks_count_ does not exceed the maximum number of Block structures that
    //    can fit in the remaining buffer bytes (temp_map_size - rel_offset).
    if (rel_offset > temp_map_size ||
        blocks_count_ > (temp_map_size - rel_offset) / sizeof(ImageHeader::Block)) {
      return ArrayRef<const ImageHeader::Block>();
    }
    return ArrayRef<const ImageHeader::Block>(
        reinterpret_cast<const ImageHeader::Block*>(temp_map_begin + rel_offset), blocks_count_);
  }

 private:
  // Absolute offset (relative to the global header) where this process's payload (ImageHeader)
  // begins.
  uint32_t image_offset_ = 0u;

  // Image blocks, only used for compressed images.
  uint32_t blocks_offset_ = 0u;
  uint32_t blocks_count_ = 0u;

  // Data size for the image data excluding the bitmap and the header. For compressed images, this
  // is the compressed size in the file.
  uint32_t data_size_ = 0u;

  // Offset into the file where the GC bitmap for this process payload begins.
  uint32_t bitmap_offset_ = 0u;
  // Size of the GC bitmap.
  uint32_t bitmap_size_ = 0u;
};

struct ProcessTocEntry {
  std::string_view process_name;
  ProcessMetadata metadata;
};

/*
 * This type holds the information necessary to fix up AppImage string
 * references.
 *
 * The first element indicates the location of a managed object with a field that needs fixing up.
 * The second element of the pair is an object-relative offset to the field in question.
 */
using AppImageReferenceOffsetInfo = std::pair<uint32_t, uint32_t>;

std::ostream& operator<<(std::ostream& os, GlobalImageHeader::ImageMethod method);
std::ostream& operator<<(std::ostream& os, ImageHeader::ImageRoot root);
EXPORT std::ostream& operator<<(std::ostream& os, ImageHeader::ImageSections section);
EXPORT std::ostream& operator<<(std::ostream& os, ImageHeader::StorageMode mode);

EXPORT std::ostream& operator<<(std::ostream& os, const ImageSection& section);

// Wrapper over LZ4_decompress_safe() that checks if return value is negative. See b/242914915.
bool LZ4_decompress_safe_checked(const char* source,
                                 char* dest,
                                 int compressed_size,
                                 int max_decompressed_size,
                                 /*out*/ size_t* decompressed_size_checked,
                                 /*out*/ std::string* error_msg);

}  // namespace art

#endif  // ART_RUNTIME_OAT_IMAGE_H_
