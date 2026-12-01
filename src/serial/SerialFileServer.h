#pragma once

#if defined(PLATFORM_ESP32) || defined(SERIAL_FILE_SERVER_TEST_HOST)

#ifdef PLATFORM_ESP32
#include "HalTypes.h"
#include <Arduino.h>
#endif
#include <cstdint>
#include <cstddef>
#include <functional>

class SerialFileServer {
public:
    SerialFileServer();
    ~SerialFileServer();

    // Non-blocking poll. Called every iteration of the main loop.
    // Returns true if the command loop was entered and exited, false otherwise.
    bool poll();

    std::function<void()> onConnect;

private:
    void runCommandLoop();

    void handleList(const char* path);
    void handleDelete(const char* path);
    void handleUpload(const char* path, uint32_t totalSize);
    void handleDownload(const char* path);
    void handleMkdir(const char* path);
    void handleInfo();

    bool readLine(char* buf, size_t maxLen, uint32_t timeoutMs);
    bool readExact(uint8_t* buf, size_t len, uint32_t timeoutMs);
    void drainSerial();
    void ensureTxDrained();
    void sendLine(const char* fmt, ...);
    void sendError(const char* code, const char* detail = nullptr);
    void getSdSpace(uint64_t& total, uint64_t& used, uint64_t& freeBytes);

    int _txBufCapacity = 0;

    // Recursive mkdir helper
    bool makeDirectory(const char* path);
    // Recursive rm helper
    bool removeDirectoryRecursively(const char* path);

    static constexpr int CHUNK_SIZE = 4096;
#if defined(BOARD_HAS_PSRAM)
    static constexpr size_t MAX_UPLOAD_CHUNK = 2048;
#else
    static constexpr size_t MAX_UPLOAD_CHUNK = 1024;
#endif
    static constexpr size_t SD_WRITE_BUF_SIZE = 4096;
    static constexpr int CMD_TIMEOUT_MS = 10000;
    static constexpr const char* PROTOCOL_VERSION = "2";
    static constexpr const char* SYNC_MAGIC = "EENK_SYNC";
};

// The canonical fallback define for EENK_VERSION_STR lives in include/eenk_version.h.
// Include it here so ESP32-only callers (SerialFileServer.cpp) can reference it
// without pulling in additional headers.
#include "eenk_version.h"

#endif // PLATFORM_ESP32 || SERIAL_FILE_SERVER_TEST_HOST
