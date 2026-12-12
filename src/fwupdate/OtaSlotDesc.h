#pragma once
// eenk — OtaSlotDesc
// Freestanding parser for the ESP-IDF esp_image_header_t + esp_app_desc_t
// prefix present at the start of every ESP32 firmware .bin and OTA partition.
//
// Layout (little-endian, fixed by ESP-IDF esp_app_format.h):
//   0x00 .. 0x17  esp_image_header_t         (24 bytes; byte 0 == 0xE9)
//   0x18 .. 0x1F  esp_image_segment_header_t (8 bytes)
//   0x20 .. 0x11F esp_app_desc_t             (256 bytes):
//     +0x00  uint32_t magic_word             (0xABCD5432)
//     +0x10  char     version[32]
//     +0x30  char     project_name[32]
//     +0x90  uint8_t  app_elf_sha256[32]
//
// Used by SdFirmwareUpdate to:
//   1. Detect whether the inactive OTA slot holds a valid firmware image.
//   2. Compare a selected SD .bin's app_elf_sha256 against the inactive slot so
//      already-installed firmwares switch in ~0.5s with zero flash writes.
//
// Kept header-only with zero ESP-IDF/Arduino dependencies so host unit tests
// can verify the parser directly under `pio test -e native`.

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace ota_slot {

static constexpr uint8_t kImageMagic = 0xE9;
static constexpr size_t kAppDescOffset = 32;  // 24B image header + 8B segment header
static constexpr size_t kAppDescSize = 256;
static constexpr size_t kProbeBytes = kAppDescOffset + kAppDescSize;  // 288 bytes
static constexpr uint32_t kAppDescMagic = 0xABCD5432u;

static constexpr size_t kVersionOffset = 0x10;      // 32 bytes inside esp_app_desc_t
static constexpr size_t kProjectNameOffset = 0x30;  // 32 bytes inside esp_app_desc_t
static constexpr size_t kElfSha256Offset = 0x90;    // 32 bytes inside esp_app_desc_t

struct OtaSlotInfo {
  bool valid = false;
  char projectName[33] = {};
  char version[33] = {};
  uint8_t elfSha256[32] = {};

  // Prebuilt Arduino-ESP32 cores bake project_name = "arduino-lib-builder"
  // into every sketch; treat that as an unspecified display name.
  bool hasMeaningfulName() const {
    return valid && projectName[0] != '\0' && strcmp(projectName, "arduino-lib-builder") != 0;
  }

  bool matchesElfSha256(const OtaSlotInfo& other) const {
    if (!valid || !other.valid) return false;
    return memcmp(elfSha256, other.elfSha256, sizeof(elfSha256)) == 0;
  }
};

inline bool isSha256Populated(const uint8_t sha[32]) {
  bool allZero = true;
  bool allFf = true;
  for (size_t i = 0; i < 32; ++i) {
    if (sha[i] != 0x00) allZero = false;
    if (sha[i] != 0xFF) allFf = false;
  }
  return !allZero && !allFf;
}

inline void copyCleanString(const uint8_t* src, size_t maxLen, char* dst, size_t dstCap) {
  if (dstCap == 0) return;
  size_t out = 0;
  for (size_t i = 0; i < maxLen && out + 1 < dstCap; ++i) {
    const uint8_t c = src[i];
    if (c == 0) break;
    if (c >= 0x20 && c < 0x7F) {
      dst[out++] = static_cast<char>(c);
    }
  }
  dst[out] = '\0';
}

inline bool parseOtaImageHeader(const uint8_t* buf, size_t len, OtaSlotInfo& out) {
  out = OtaSlotInfo{};
  if (!buf || len < kProbeBytes) return false;
  if (buf[0] != kImageMagic) return false;

  const uint8_t* desc = buf + kAppDescOffset;
  const uint32_t magic = static_cast<uint32_t>(desc[0]) |
                         (static_cast<uint32_t>(desc[1]) << 8) |
                         (static_cast<uint32_t>(desc[2]) << 16) |
                         (static_cast<uint32_t>(desc[3]) << 24);
  if (magic != kAppDescMagic) return false;

  const uint8_t* sha = desc + kElfSha256Offset;
  if (!isSha256Populated(sha)) return false;

  memcpy(out.elfSha256, sha, sizeof(out.elfSha256));
  copyCleanString(desc + kProjectNameOffset, 32, out.projectName, sizeof(out.projectName));
  copyCleanString(desc + kVersionOffset, 32, out.version, sizeof(out.version));
  out.valid = true;
  return true;
}

// Streaming fallback detector for unmodified Arduino-ESP32 builds whose
// esp_app_desc.project_name is still "arduino-lib-builder". Scans the first
// ~128 KB of a firmware image across arbitrary chunk boundaries.
// CrossPlay contains both "CrossPoint-ESP32-" and "CrossPlay-ESP32-", so
// CrossPlay takes precedence when both are observed.
class KnownAppScanner {
 public:
  static constexpr size_t kScanLimitBytes = 128 * 1024;

  void feed(const uint8_t* data, size_t len) {
    if (!data) return;
    static constexpr const char kCrossPlay[] = "CrossPlay-ESP32-";
    static constexpr size_t kCrossPlayLen = sizeof(kCrossPlay) - 1;
    static constexpr const char kCrossPoint[] = "CrossPoint-ESP32-";
    static constexpr size_t kCrossPointLen = sizeof(kCrossPoint) - 1;

    for (size_t i = 0; i < len; ++i) {
      const char c = static_cast<char>(data[i]);
      if (!_foundCrossPlay) {
        if (c == kCrossPlay[_cpPlayMatched]) {
          if (++_cpPlayMatched == kCrossPlayLen) _foundCrossPlay = true;
        } else {
          _cpPlayMatched = (c == kCrossPlay[0]) ? 1 : 0;
        }
      }
      if (!_foundCrossPoint) {
        if (c == kCrossPoint[_cpPointMatched]) {
          if (++_cpPointMatched == kCrossPointLen) _foundCrossPoint = true;
        } else {
          _cpPointMatched = (c == kCrossPoint[0]) ? 1 : 0;
        }
      }
    }
  }

  const char* detectedName() const {
    if (_foundCrossPlay) return "CrossPlay";
    if (_foundCrossPoint) return "CrossPoint";
    return nullptr;
  }

 private:
  size_t _cpPlayMatched = 0;
  size_t _cpPointMatched = 0;
  bool _foundCrossPlay = false;
  bool _foundCrossPoint = false;
};

}  // namespace ota_slot
