#pragma once
#if defined(PLATFORM_ESP32) && !defined(USE_SD_MMC)

#include "hal/IStorage.h"
#include <SD.h>

class EspSdStorage : public IStorage {
public:
  EspSdStorage();
  ~EspSdStorage() override;

  // Initialize the SPI SD card using pins/settings from BoardConfig::ACTIVE.sd.
  // Must be called AFTER the display has initialized the shared SPI bus (if shared).
  bool begin();
  static bool isMounted();
  static void resetMountState();

  const unsigned char *readFileBinary(const char *path, std::size_t *outSize) override;
  void freeBuffer(const unsigned char *buf) override;
  bool writeFileBinary(const char *path, const unsigned char *data, std::size_t size) override;
  bool writeStream(const char *path, const std::function<bool(IFileWriter &)> &writer) override;
  bool readStream(const char *path, const std::function<bool(IFileReader &)> &reader) override;
  bool renameFile(const char *oldPath, const char *newPath) override;
  bool deleteFile(const char *path) override;
  bool fileExists(const char *path) override;

private:
  bool _initialized = false;
};

#endif // PLATFORM_ESP32 && !USE_SD_MMC
