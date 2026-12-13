#if defined(PLATFORM_ESP32) && defined(USE_SD_MMC)

#include "EspSdmmcStorage.h"
#include <Arduino.h>
#include <BoardConfig.h>
#include <SD_MMC.h>
#include <driver/gpio.h>
#include <cstdlib>
#if defined(BOARD_HAS_PSRAM)
#include <esp_heap_caps.h>
#endif

static bool s_sdmmcMounted = false;

EspSdmmcStorage::EspSdmmcStorage() {}

EspSdmmcStorage::~EspSdmmcStorage() {}

bool EspSdmmcStorage::isMounted() { return s_sdmmcMounted; }

void EspSdmmcStorage::resetMountState() { s_sdmmcMounted = false; }

bool EspSdmmcStorage::begin() {
  if (_initialized || s_sdmmcMounted) {
    _initialized = true;
    return true;
  }

  const auto &sdmmc = BoardConfig::ACTIVE.sdmmc;
  const auto &sd = BoardConfig::ACTIVE.sd;
  const bool oneBit = (sdmmc.busWidth == 1);

  const int pwrPin = sd.powerEnable;
  const int onLevel = sd.powerActiveHigh ? HIGH : LOW;
  const int offLevel = sd.powerActiveHigh ? LOW : HIGH;

  if (pwrPin >= 0) {
    gpio_hold_dis(static_cast<gpio_num_t>(pwrPin));
    pinMode(pwrPin, OUTPUT);
  }

  for (int retry = 0; retry < 3; ++retry) {
    if (pwrPin >= 0) {
      digitalWrite(pwrPin, offLevel);
      delay(80);
      digitalWrite(pwrPin, onLevel);
      delay(120);
    }

    bool pinsOk = oneBit
        ? SD_MMC.setPins(sdmmc.clk, sdmmc.cmd, sdmmc.d0, -1, -1, -1)
        : SD_MMC.setPins(sdmmc.clk, sdmmc.cmd, sdmmc.d0, sdmmc.d1, sdmmc.d2, sdmmc.d3);
    if (!pinsOk) {
      Serial.println("[SDMMC] Failed to set SDMMC pins");
    }

    if (SD_MMC.begin("/sdcard", oneBit, false /* format_if_mount_failed */, SDMMC_FREQ_DEFAULT, 16)) {
      Serial.printf("[SDMMC] SD_MMC mounted successfully at /sdcard (%u-bit)\n",
                    (unsigned)sdmmc.busWidth);
      _initialized = true;
      s_sdmmcMounted = true;
      return true;
    }

    Serial.printf("[SDMMC] SD_MMC mount attempt %d failed. Retrying...\n", retry + 1);
    SD_MMC.end();
  }

  Serial.println("[SDMMC] Failed to mount SD_MMC card after retries.");
  return false;
}

const unsigned char *EspSdmmcStorage::readFileBinary(const char *path, std::size_t *outSize) {
  if (outSize) *outSize = 0;
  if (!_initialized && !begin()) return nullptr;

  File f = SD_MMC.open(path, FILE_READ);
  if (!f) {
    Serial.printf("[SDMMC] Failed to open file: %s\n", path);
    return nullptr;
  }

  size_t size = f.size();
  if (size == 0) {
    f.close();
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
    f.close();
    return nullptr;
  }

  size_t readBytes = f.read(buf, size);
  f.close();
  buf[readBytes] = '\0';
  if (outSize) *outSize = readBytes;
  return buf;
}

void EspSdmmcStorage::freeBuffer(const unsigned char *buf) {
  if (buf) {
    std::free((void *)buf);
  }
}

class EspSdmmcFileWriter : public IFileWriter {
  File &_f;

public:
  explicit EspSdmmcFileWriter(File &f) : _f(f) {}
  bool write(const void *data, std::size_t size) override {
    if (!_f) return false;
    return _f.write(static_cast<const uint8_t *>(data), size) == size;
  }
};

bool EspSdmmcStorage::writeStream(const char *path, const std::function<bool(IFileWriter &)> &writer) {
  if (!_initialized && !begin()) return false;
  File f = SD_MMC.open(path, FILE_WRITE);
  if (!f) return false;
  EspSdmmcFileWriter fw(f);
  bool ok = writer(fw);
  f.close();
  return ok;
}

class EspSdmmcFileReader : public IFileReader {
  File &_f;

public:
  explicit EspSdmmcFileReader(File &f) : _f(f) {}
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

bool EspSdmmcStorage::readStream(const char *path, const std::function<bool(IFileReader &)> &reader) {
  if (!_initialized && !begin()) return false;
  File f = SD_MMC.open(path, FILE_READ);
  if (!f) return false;
  EspSdmmcFileReader fr(f);
  bool ok = reader(fr);
  f.close();
  return ok;
}

bool EspSdmmcStorage::renameFile(const char *oldPath, const char *newPath) {
  if (!_initialized && !begin()) return false;
  if (SD_MMC.exists(newPath)) {
    SD_MMC.remove(newPath);
  }
  return SD_MMC.rename(oldPath, newPath);
}

bool EspSdmmcStorage::writeFileBinary(const char *path, const unsigned char *data, std::size_t size) {
  if (!_initialized && !begin()) return false;
  File f = SD_MMC.open(path, FILE_WRITE);
  if (!f) return false;
  size_t written = f.write(data, size);
  f.close();
  return written == size;
}

bool EspSdmmcStorage::deleteFile(const char *path) {
  if (!_initialized && !begin()) return false;
  return SD_MMC.remove(path);
}

bool EspSdmmcStorage::fileExists(const char *path) {
  if (!_initialized && !begin()) return false;
  return SD_MMC.exists(path);
}

#endif // PLATFORM_ESP32 && USE_SD_MMC
