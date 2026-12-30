#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

namespace eenk {

struct ZBlorbInfo {
  bool isBlorb = false;
  size_t zcodeOffset = 0;
  size_t zcodeSize = 0;
  std::string title;
  std::string author;
  std::string headline;
  std::string description;
  std::string ifid;
  size_t coverOffset = 0;
  size_t coverSize = 0;
  bool coverIsPng = false;
};

// Lightweight streaming metadata + cover-art probe (works via random-access reads
// without loading the full story or cover image into RAM).
struct ZStoryProbe {
  bool isBlorb = false;
  uint8_t zVersion = 0;
  uint16_t release = 0;
  char serial[7] = {};
  uint16_t checksum = 0;
  std::string title;
  std::string author;
  std::string headline;
  std::string description;
  std::string ifid;
  size_t coverOffset = 0;
  size_t coverSize = 0;
  bool coverIsPng = false;
};

// Callback returning number of bytes actually read into `dst` starting at `offset`.
using ZReadAtFn = size_t (*)(void* user, size_t offset, uint8_t* dst, size_t len);

// Inspect a raw story file or Blorb (.zblorb / .zlb) buffer in memory.
// If the buffer is a Blorb container ("FORM....IFRS"), locates the ZCOD chunk,
// optional frontispiece cover (Fspc -> RIdx -> PNG/JPEG), and Treaty of Babel XML (IFmd).
// If it is a raw Z-code file (v1-v5, v7-v8), sets zcodeOffset=0, zcodeSize=size.
bool parseZStoryContainer(const uint8_t* data, size_t size, ZBlorbInfo& out);

// Stream-probe a Z-code or Z-Blorb file via random-access reads (typically 1 read for
// raw .z3-.z8, ~5 small seeks for .zblorb). If `fileSize == 0`, Blorb bounds are derived
// from the FORM chunk length. Returns true if the file is a valid Z-machine story.
bool probeZStoryMetadata(ZReadAtFn readAt, void* user, size_t fileSize, ZStoryProbe& out);

// Format the standard Treaty of Babel IFID ("ZCODE-<release>-<serial>-<checksum>")
// from a 64-byte Z-machine header.
std::string computeZCodeIfid(const uint8_t* zHdr64);

// Returns true if the filename has a recognized Z-machine extension
// (.z1-.z5, .z7, .z8, .zblorb, .zlb).
bool isZStoryFilename(const char* path);

}  // namespace eenk
