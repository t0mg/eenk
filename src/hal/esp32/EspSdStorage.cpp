#if defined(PLATFORM_ESP32) && !defined(USE_SD_MMC)

#include "EspSdStorage.h"
#include <Arduino.h>
#include <BoardConfig.h>
#include <SPI.h>
#include <driver/gpio.h>
#include <cstdlib>
#if defined(BOARD_HAS_PSRAM)
#include <esp_heap_caps.h>
#endif

static bool s_sdMounted = false;

EspSdStorage::EspSdStorage() {}

EspSdStorage::~EspSdStorage() {}

bool EspSdStorage::isMounted() { return s_sdMounted; }

void EspSdStorage::resetMountState() { s_sdMounted = false; }

bool EspSdStorage::begin() {
  if (_initialized || s_sdMounted) {
    _initialized = true;
    return true;
  }

  const auto &sd = BoardConfig::ACTIVE.sd;
  const auto &d = BoardConfig::ACTIVE.display;
  if (sd.cs < 0) {
    Serial.println("[SD] No SPI SD CS pin configured in BoardConfig.");
    return false;
  }

  // Ensure SD power rail is enabled (respecting polarity) and CS is deselected.
  BoardConfig::releaseSdRail();
  if (sd.powerEnable >= 0) {
    delay(50);
  }

  // On shared-bus boards, ensure display CS is deselected before probing SD.
  if (!sd.separateSpi && d.cs >= 0) {
    pinMode(d.cs, OUTPUT);
    digitalWrite(d.cs, HIGH);
  }

  const int8_t sclk = sd.sclk >= 0 ? sd.sclk : d.sclk;
  const int8_t mosi = sd.mosi >= 0 ? sd.mosi : d.mosi;
  const int8_t miso = sd.miso;

  // On separate-bus boards (or if shared bus wasn't started yet), initialize SPI.
  if (sclk >= 0 && miso >= 0 && mosi >= 0) {
    if (sd.separateSpi || !SPI.bus()) {
      SPI.begin(sclk, miso, mosi, sd.cs);
    } else if (!spiAttachMISO(SPI.bus(), miso)) {
      Serial.printf("[SD] Warning: failed to attach MISO (GPIO%d) to live SPI bus\n",
                    miso);
    }
  }

  // Step down SPI clock speeds on failure: shared EPD+SD buses (e.g. Sticky,
  // M5Paper) can fail sector reads at 25-40 MHz even when 400 kHz CMD0 passes.
  const uint32_t initialHz = sd.spiHz > 0 ? sd.spiHz : 20000000U;
  uint32_t freqs[3] = {initialHz, 0, 0};
  int numFreqs = 1;
  if (initialHz > 10000000U) {
    freqs[numFreqs++] = 10000000U;
  }
  if (freqs[numFreqs - 1] > 4000000U) {
    freqs[numFreqs++] = 4000000U;
  }

  for (int i = 0; i < numFreqs; ++i) {
    const uint32_t spiHz = freqs[i];

    // Before the final low-speed retry on a power-gated SD slot, power-cycle
    // the card rail in case the card latched in a bad state across reboot.
    if (i == numFreqs - 1 && i > 0 && sd.powerEnable >= 0) {
      const auto pwrGpio = static_cast<gpio_num_t>(sd.powerEnable);
      gpio_hold_dis(pwrGpio);
      pinMode(sd.powerEnable, OUTPUT);
      digitalWrite(sd.cs, HIGH);
      digitalWrite(sd.powerEnable, sd.powerActiveHigh ? LOW : HIGH);
      delay(50);
      digitalWrite(sd.powerEnable, sd.powerActiveHigh ? HIGH : LOW);
      delay(100);
    }

    if (SD.begin(sd.cs, SPI, spiHz, "/sd", 8)) {
      const uint8_t cardType = SD.cardType();
      const uint64_t cardMb = SD.cardSize() / (1024ULL * 1024ULL);
      Serial.printf(
          "[SD] Mounted OK (CS=%d SCLK=%d MISO=%d MOSI=%d PWR=%d freq=%lu Hz type=%u size=%llu MB)\n",
          sd.cs, sclk, miso, mosi, sd.powerEnable, (unsigned long)spiHz,
          (unsigned)cardType, (unsigned long long)cardMb);
      _initialized = true;
      s_sdMounted = true;
      return true;
    }

    Serial.printf(
        "[SD] Mount attempt %d/%d failed (CS=%d SCLK=%d MISO=%d MOSI=%d PWR=%d freq=%lu Hz)\n",
        i + 1, numFreqs, sd.cs, sclk, miso, mosi, sd.powerEnable,
        (unsigned long)spiHz);
    SD.end();
  }

  Serial.println("[SD] All SD mount attempts failed (note: card must be FAT32, not exFAT).");
  return false;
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
