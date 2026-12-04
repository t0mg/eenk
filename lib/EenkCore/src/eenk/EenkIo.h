#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>

namespace eenk {

// Freestanding streaming writer interface (matches eenk IFileWriter).
class IWriter {
 public:
  virtual ~IWriter() = default;
  virtual bool write(const void* data, size_t size) = 0;
};

// Freestanding streaming reader interface (matches eenk IFileReader).
class IReader {
 public:
  virtual ~IReader() = default;
  virtual size_t read(void* dest, size_t size) = 0;
  virtual bool seek(size_t offset) = 0;
  virtual size_t tell() const = 0;
  virtual size_t size() const = 0;
};

// Freestanding filesystem callbacks used by SaveStore.
// Host firmwares bind these to IStorage (eenk) or HalStorage (CrossPlay).
struct FileSystemOps {
  std::function<bool(const char* path)> fileExists;
  std::function<bool(const char* path, const std::function<bool(IReader&)>& fn)> readStream;
  std::function<bool(const char* path, const std::function<bool(IWriter&)>& fn)> writeStream;
  std::function<bool(const char* oldPath, const char* newPath)> renameFile;
  std::function<bool(const char* path)> deleteFile;
};

using SnapshotStreamFn = std::function<size_t(IWriter&)>;

// 32-bit FNV-1a hash (used by .media sidecar dictionaries).
inline uint32_t fnv1a32(const char* s, size_t count) {
  uint32_t hash = 2166136261u;
  for (size_t i = 0; i < count; ++i) {
    hash ^= static_cast<uint8_t>(s[i]);
    hash *= 16777619u;
  }
  return hash;
}

inline uint32_t fnv1a32(const char* s) {
  uint32_t hash = 2166136261u;
  if (!s) return hash;
  while (*s) {
    hash ^= static_cast<uint8_t>(*s++);
    hash *= 16777619u;
  }
  return hash;
}

// Standard IEEE 802.3 CRC-32 (used for storyHash in ENK1/ENK2/ENK3 saves).
inline uint32_t crc32(const uint8_t* data, size_t length) {
  uint32_t crc = 0xFFFFFFFFu;
  if (!data) return 0;
  for (size_t i = 0; i < length; ++i) {
    crc ^= data[i];
    for (int j = 0; j < 8; ++j) {
      crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
  }
  return ~crc;
}

}  // namespace eenk
