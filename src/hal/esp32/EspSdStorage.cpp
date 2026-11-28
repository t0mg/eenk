#if defined(PLATFORM_ESP32) && !defined(USE_SD_MMC)

#include "EspSdStorage.h"
#include <Arduino.h>
#include <BoardConfig.h>
#include <SPI.h>
#include <cstdlib>
#if defined(BOARD_HAS_PSRAM)
#include <esp_heap_caps.h>
#endif

static bool s_sdMounted = false;

EspSdStorage::EspSdStorage() {}

EspSdStorage::~EspSdStorage() {}

bool EspSdStorage::begin() {
  if (_initialized || s_sdMounted) {
    _initialized = true;
    return true;
  }

  const auto &sd = BoardConfig::ACTIVE.sd;
  if (sd.cs < 0) {
    Serial.println("[SD] No SPI SD CS pin configured in BoardConfig.");
    return false;
  }

  // Ensure SD power rail is enabled (respecting polarity) and CS is deselected.
  BoardConfig::releaseSdRail();
  if (sd.powerEnable >= 0) {
    delay(20);
  }

  const uint32_t spiHz = sd.spiHz > 0 ? sd.spiHz : 40000000U;

  // On shared-bus boards (e.g. X4, Sticky), SPI is already initialized by
  // EspEinkDisplay with MISO attached; do NOT re-call SPI.begin() here.
  // On separate-bus boards, initialize the dedicated SPI pins first.
  if (sd.separateSpi && sd.sclk >= 0 && sd.miso >= 0 && sd.mosi >= 0) {
    SPI.begin(sd.sclk, sd.miso, sd.mosi, sd.cs);
  }

  if (!SD.begin(sd.cs, SPI, spiHz, "/sd", 8)) {
    Serial.printf("[SD] SD card init failed (CS=%d, freq=%lu Hz)\n",
                  sd.cs, (unsigned long)spiHz);
    return false;
  }

  Serial.printf("[SD] SD card detected (CS=%d, freq=%lu Hz)\n",
                sd.cs, (unsigned long)spiHz);
  _initialized = true;
  s_sdMounted = true;
  return true;
}

const unsigned char *EspSdStorage::readFileBinary(const char *path, std::size_t *outSize) {
  if (outSize) *outSize = 0;
  if (!_initialized && !begin()) return nullptr;

  File file = SD.open(path, FILE_READ);
  if (!file) {
    Serial.printf("[SD] File not found: %s\n", path);
    return nullptr;
  }

  std::size_t size = file.size();
  if (size == 0) {
    file.close();
    return nullptr;
  }

  unsigned char *buf = static_cast<unsigned char *>(std::malloc(size + 1));
#if defined(BOARD_HAS_PSRAM)
  if (!buf) {
    buf = static_cast<unsigned char *>(
        heap_caps_malloc(size + 1, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  }
#endif
  if (!buf) {
    Serial.printf("[SD] malloc failed for %u bytes\n", (unsigned)size);
    file.close();
    return nullptr;
  }

  std::size_t bytesRead = file.read(buf, size);
  file.close();

  if (bytesRead != size) {
    Serial.printf("[SD] Short read: got %u of %u bytes\n",
                  (unsigned)bytesRead, (unsigned)size);
    std::free(buf);
    return nullptr;
  }

  buf[bytesRead] = '\0';
  if (outSize) {
    *outSize = bytesRead;
  }
  Serial.printf("[SD] Read %u bytes from %s\n", (unsigned)bytesRead, path);
  return buf;
}

void EspSdStorage::freeBuffer(const unsigned char *buf) {
  if (buf) {
    std::free((void *)buf);
  }
}

class EspSdFileWriter : public IFileWriter {
  File &_f;

public:
  explicit EspSdFileWriter(File &f) : _f(f) {}
  bool write(const void *data, std::size_t size) override {
    if (!_f) return false;
    return _f.write(static_cast<const uint8_t *>(data), size) == size;
  }
};

bool EspSdStorage::writeStream(const char *path, const std::function<bool(IFileWriter &)> &writer) {
  if (!_initialized && !begin()) return false;
  File file = SD.open(path, FILE_WRITE);
  if (!file) return false;
  EspSdFileWriter fw(file);
  bool ok = writer(fw);
  file.close();
  return ok;
}

class EspSdFileReader : public IFileReader {
  File &_f;

public:
  explicit EspSdFileReader(File &f) : _f(f) {}
  size_t read(void *dest, size_t size) override {
    if (!_f) return 0;
    return _f.read(static_cast<uint8_t *>(dest), size);
  }
  bool seek(size_t offset) override {
    if (!_f) return false;
    return _f.seek(offset);
  }
  size_t tell() const override {
    if (!_f) return 0;
    return _f.position();
  }
  size_t size() const override {
    if (!_f) return 0;
    return _f.size();
  }
};

bool EspSdStorage::readStream(const char *path, const std::function<bool(IFileReader &)> &reader) {
  if (!_initialized && !begin()) return false;
  File file = SD.open(path, FILE_READ);
  if (!file) return false;
  EspSdFileReader fr(file);
  bool ok = reader(fr);
  file.close();
  return ok;
}

bool EspSdStorage::renameFile(const char *oldPath, const char *newPath) {
  if (!_initialized && !begin()) return false;
  if (SD.exists(newPath)) {
    SD.remove(newPath);
  }
  return SD.rename(oldPath, newPath);
}

bool EspSdStorage::writeFileBinary(const char *path, const unsigned char *data, std::size_t size) {
  if (!_initialized && !begin()) return false;
  File file = SD.open(path, FILE_WRITE);
  if (!file) return false;
  size_t written = file.write(data, size);
  file.close();
  return written == size;
}

bool EspSdStorage::deleteFile(const char *path) {
  if (!_initialized && !begin()) return false;
  return SD.remove(path);
}

bool EspSdStorage::fileExists(const char *path) {
  if (!_initialized && !begin()) return false;
  return SD.exists(path);
}

#endif // PLATFORM_ESP32 && !USE_SD_MMC
