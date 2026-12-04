#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>

#include "EenkIo.h"

namespace eenk {

// 128-byte binary header prepended to compiled Ink .bin files by eenky.
struct StoryMetadata {
  static constexpr uint32_t MAGIC = 0x6B6E6565u;  // "eenk" little-endian
  static constexpr uint16_t VERSION = 1;
  static constexpr size_t SIZE = 128;

  static constexpr uint32_t FLAG_HAS_MEDIA_SIDECAR = 1u << 0;
  static constexpr uint32_t FLAG_AUTO_CHECKPOINT = 1u << 1;

  uint32_t magic;        // 0x6B6E6565                          offset   0
  uint16_t version;      // 1                                   offset   4
  uint16_t headerSize;   // sizeof this struct = 128            offset   6
  char title[64];        // null-terminated UTF-8 title         offset   8
  char author[32];       // null-terminated UTF-8 author        offset  72
  uint32_t compileTime;  // Unix timestamp                      offset 104
  uint32_t flags;        // bit 0: media sidecar, bit 1: autocp offset 108
  uint8_t fontNameLen;   // 0 = no hint; >0 = valid byte count  offset 112
  char fontName[15];     // null-padded font stem               offset 113

  bool hasMediaSidecar() const { return (flags & FLAG_HAS_MEDIA_SIDECAR) != 0; }
  bool hasAutoCheckpoint() const { return (flags & FLAG_AUTO_CHECKPOINT) != 0; }

  // Copy the font stem into buf[bufLen]. Returns false if no hint or buf too small.
  bool getFontStem(char* buf, size_t bufLen) const {
    if (fontNameLen == 0 || bufLen == 0) return false;
    uint8_t len = fontNameLen < 15 ? fontNameLen : 15;
    if (len >= bufLen) return false;
    std::memcpy(buf, fontName, len);
    buf[len] = '\0';
    return true;
  }

  static bool parse(const uint8_t* buf, size_t bufLen, StoryMetadata* out);
  static bool hasHeader(const uint8_t* buf, size_t bufLen);

  // Derive canonical save path ("/.eenk_saves/<folder-or-stem>.sav").
  static void getSavePath(const char* storyBinPath, char* outSavePath, size_t maxLen);
};

static_assert(sizeof(StoryMetadata) == StoryMetadata::SIZE, "StoryMetadata must be exactly 128 bytes");

// Extract base stem (without extension) and parent directory from a story path.
void parseStoryPath(const char* storyPath, std::string& outBase, std::string& outDir);

// Replace the extension of storyPath with ".media" (or append ".media").
std::string mediaPathForStory(const char* storyPath);

// Entry in an ENKM .media sidecar file.
struct ImageMeta {
  uint32_t offset = 0;
  uint32_t size = 0;
  uint32_t width = 0;
  uint32_t height = 0;
};

// Freestanding parser and lookup table for ENKM .media sidecar dictionaries.
class MediaIndex {
 public:
  static constexpr uint32_t kDefaultImageHeight = 280;
  static constexpr uint32_t kMaxSaneEntries = 4096;

  void clear() { _entries.clear(); }
  bool empty() const { return _entries.empty(); }
  size_t size() const { return _entries.size(); }

  // Parse the ENKM header + dictionary from a stream positioned at offset 0.
  bool load(IReader& reader);

  // Look up an image by its path string (hashed with FNV-1a 32-bit).
  bool lookup(const char* imagePath, ImageMeta& outMeta) const;

  // Look up by precomputed FNV-1a hash (e.g. "__cover__", "__thumbnail__").
  bool lookupHash(uint32_t hash, ImageMeta& outMeta) const;

  int getImageHeight(const char* imagePath) const;

 private:
  std::map<uint32_t, ImageMeta> _entries;
};

}  // namespace eenk
