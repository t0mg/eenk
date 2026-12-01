#if defined(PLATFORM_ESP32) || defined(SERIAL_FILE_SERVER_TEST_HOST)

#include "SerialFileServer.h"
#ifdef PLATFORM_ESP32
#include <rom/crc.h>
#if defined(ARDUINO_USB_MODE) && ARDUINO_USB_MODE && \
    defined(ARDUINO_USB_CDC_ON_BOOT) && ARDUINO_USB_CDC_ON_BOOT && \
    defined(SOC_USB_SERIAL_JTAG_SUPPORTED) && SOC_USB_SERIAL_JTAG_SUPPORTED
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wvolatile"
#include "hal/usb_serial_jtag_ll.h"
#pragma GCC diagnostic pop
#endif
#endif
#include <cinttypes>
#include <cstdio>
#include <cstring>
#include <cstdarg>
#include <algorithm>
#include <memory>
#include <new>

SerialFileServer::SerialFileServer() {
}

SerialFileServer::~SerialFileServer() {
}

void SerialFileServer::getSdSpace(uint64_t& total, uint64_t& used, uint64_t& freeBytes) {
    total = SD_FS.totalBytes();
    if (total == 0) {
        total = SD_FS.cardSize();
    }
    used = SD_FS.usedBytes();
    freeBytes = (total > used) ? (total - used) : 0;
}

void SerialFileServer::drainSerial() {
    while (Serial.available()) {
        Serial.read();
    }
}

bool SerialFileServer::poll() {
    if (!Serial.available()) {
        return false;
    }

    char buf[128];
    if (readLine(buf, sizeof(buf), 50)) {
        const size_t bufLen = strlen(buf);
        const size_t magicLen = strlen(SYNC_MAGIC);
        const bool isSync = (bufLen >= magicLen &&
                             strcmp(buf + (bufLen - magicLen), SYNC_MAGIC) == 0);
        if (isSync) {
            // Reply with OK EENK immediately BEFORE onConnect() (blocking e-ink
            // refresh) and BEFORE any SD FAT scan so both v1 (500 ms sync
            // timeout) and v2 clients complete handshake on the first attempt.
            sendLine("OK EENK %s %llu %s %u",
                     PROTOCOL_VERSION,
                     0ULL,
                     EENK_VERSION_STR,
                     (unsigned)MAX_UPLOAD_CHUNK);
            if (onConnect) {
                onConnect();
            }
            runCommandLoop();
            return true;
        }
    }

    // Not sync, drain/ignore the data (it's probably debug noise from the host)
    drainSerial();

    return false;
}

void SerialFileServer::runCommandLoop() {
#if defined(ARDUINO_USB_MODE) && ARDUINO_USB_MODE && \
    defined(ARDUINO_USB_CDC_ON_BOOT) && ARDUINO_USB_CDC_ON_BOOT
    // Give the host browser/Electron enough headroom for GC or UI stalls
    // without HWCDC falsely declaring the USB link disconnected.
    Serial.setTxTimeoutMs(1000);
#endif

    char line[512];
#if defined(ARDUINO_USB_MODE) && ARDUINO_USB_MODE && \
    defined(ARDUINO_USB_CDC_ON_BOOT) && ARDUINO_USB_CDC_ON_BOOT
    uint32_t unpluggedSince = 0;
#endif

    while (true) {
        if (!Serial.available()) {
#if defined(ARDUINO_USB_MODE) && ARDUINO_USB_MODE && \
    defined(ARDUINO_USB_CDC_ON_BOOT) && ARDUINO_USB_CDC_ON_BOOT
            if (!HWCDC::isPlugged()) {
                if (unpluggedSince == 0) {
                    unpluggedSince = millis();
                } else if (millis() - unpluggedSince >= 1500) {
                    Serial.println("[SerialFileServer] USB unplugged, exiting command mode");
                    break;
                }
            } else {
                unpluggedSince = 0;
            }
#endif
            delay(5);
            continue;
        }
#if defined(ARDUINO_USB_MODE) && ARDUINO_USB_MODE && \
    defined(ARDUINO_USB_CDC_ON_BOOT) && ARDUINO_USB_CDC_ON_BOOT
        unpluggedSince = 0;
#endif

        if (!readLine(line, sizeof(line), CMD_TIMEOUT_MS)) {
            continue;
        }

        // Ignore stray blank lines so they cannot inject spurious ERR responses
        if (line[0] == '\0') {
            continue;
        }

        // Parse command: find first space
        char* space = strchr(line, ' ');
        const char* cmd = line;
        const char* args = nullptr;
        if (space) {
            *space = '\0';
            args = space + 1;
        }

        if (strcmp(cmd, "DISCONNECT") == 0) {
            sendLine("OK BYE");
            Serial.flush();
            break;
        } else if (strcmp(cmd, "LIST") == 0 && args) {
            handleList(args);
        } else if (strcmp(cmd, "DELETE") == 0 && args) {
            handleDelete(args);
        } else if (strcmp(cmd, "UPLOAD") == 0 && args) {
            // Use strrchr so paths containing spaces (e.g. EPUB filenames) work
            const char* space2 = strrchr(args, ' ');
            if (space2 && space2 > args) {
                char path[256];
                size_t pathLen = static_cast<size_t>(space2 - args);
                if (pathLen >= sizeof(path)) pathLen = sizeof(path) - 1;
                memcpy(path, args, pathLen);
                path[pathLen] = '\0';
                uint32_t size = strtoul(space2 + 1, nullptr, 10);
                handleUpload(path, size);
            } else {
                sendError("INVALID_CMD", "UPLOAD missing size");
            }
        } else if (strcmp(cmd, "DOWNLOAD") == 0 && args) {
            handleDownload(args);
        } else if (strcmp(cmd, "MKDIR") == 0 && args) {
            handleMkdir(args);
        } else if (strcmp(cmd, "INFO") == 0) {
            handleInfo();
        } else if (strcmp(cmd, "ABORT") == 0) {
            sendLine("OK ABORT");
        } else if (strcmp(cmd, "EENK_SYNC") == 0) {
            // Reply with full OK EENK greeting even when already in command
            // mode so reconnecting after an abrupt client close succeeds on
            // the first try.
            sendLine("OK EENK %s %llu %s %u",
                     PROTOCOL_VERSION,
                     0ULL,
                     EENK_VERSION_STR,
                     (unsigned)MAX_UPLOAD_CHUNK);
        } else {
            sendError("INVALID_CMD", cmd);
        }
    }

#if defined(ARDUINO_USB_MODE) && ARDUINO_USB_MODE && \
    defined(ARDUINO_USB_CDC_ON_BOOT) && ARDUINO_USB_CDC_ON_BOOT
    Serial.setTxTimeoutMs(100);
#endif

    Serial.println("[SerialFileServer] Exited command mode");
}

void SerialFileServer::handleList(const char* path) {
    File dir = SD_FS.open(path);
    if (!dir || !dir.isDirectory()) {
        sendError("NOT_FOUND", path);
        if (dir) dir.close();
        return;
    }

    while (true) {
        File entry = dir.openNextFile();
        if (!entry) {
            break;
        }
        const char* name = entry.name();

        // Extract base name
        const char* lastSlash = strrchr(name, '/');
        const char* baseName = lastSlash ? lastSlash + 1 : name;

        if (baseName[0] != '.' && strcasecmp(baseName, "System Volume Information") != 0) {
            const char* type = entry.isDirectory() ? "D" : "F";
            size_t size = entry.isDirectory() ? 0 : entry.size();
            sendLine("FILE %s %u %s", type, (unsigned)size, baseName);
        }
        entry.close();
    }
    dir.close();
    sendLine("END");
}

void SerialFileServer::handleDelete(const char* path) {
    if (!SD_FS.exists(path)) {
        sendLine("ERR_NOT_FOUND File does not exist");
        return;
    }

    File f = SD_FS.open(path);
    bool isDir = f ? f.isDirectory() : false;
    if (f) f.close();

    bool success = isDir ? removeDirectoryRecursively(path) : SD_FS.remove(path);
    if (success) {
        sendLine("OK DELETE");

        // Extract stem and delete reconstructable cache
        const char* lastSlash = strrchr(path, '/');
        const char* filename = lastSlash ? lastSlash + 1 : path;
        char stem[128];
        strncpy(stem, filename, sizeof(stem) - 1);
        stem[sizeof(stem) - 1] = '\0';
        char* dot = strrchr(stem, '.');
        if (dot) *dot = '\0';

        char cachePath[256];
        snprintf(cachePath, sizeof(cachePath), "/.eenk_cache/%s", stem);
        if (SD_FS.exists(cachePath)) {
            removeDirectoryRecursively(cachePath);
        }
    } else {
        sendError("IO_ERROR");
    }
}

void SerialFileServer::handleUpload(const char* path, uint32_t totalSize) {
    // Create parent directories if needed
    char parentPath[256];
    strncpy(parentPath, path, sizeof(parentPath) - 1);
    parentPath[sizeof(parentPath) - 1] = '\0';
    char* lastSlash = strrchr(parentPath, '/');
    bool hasParentDir = (lastSlash && lastSlash != parentPath);
    if (hasParentDir) {
        *lastSlash = '\0';
        makeDirectory(parentPath);
    }

    // Check if card has enough space (guard against transient total == 0)
    uint64_t total = 0, used = 0, freeBytes = 0;
    getSdSpace(total, used, freeBytes);
    if (total > 0 && static_cast<uint64_t>(totalSize) > freeBytes) {
        sendLine("ERR_NOSPACE Not enough storage space");
        return;
    }

    // Write into a hidden temporary file in the same directory so a failed
    // retry never corrupts or deletes an existing file.
    char tmpPath[280];
    if (hasParentDir) {
        snprintf(tmpPath, sizeof(tmpPath), "%s/.eenk_upload.tmp", parentPath);
    } else {
        snprintf(tmpPath, sizeof(tmpPath), "/.eenk_upload.tmp");
    }
    if (SD_FS.exists(tmpPath)) {
        SD_FS.remove(tmpPath);
    }

    std::unique_ptr<uint8_t[]> chunkBuf(new (std::nothrow) uint8_t[MAX_UPLOAD_CHUNK]);
    std::unique_ptr<uint8_t[]> writeBuf(new (std::nothrow) uint8_t[SD_WRITE_BUF_SIZE]);
    if (!chunkBuf || !writeBuf) {
        sendError("OOM", "Failed to allocate upload buffers");
        return;
    }

    File f = SD_FS.open(tmpPath, FILE_WRITE);
    if (!f) {
        sendError("IO_ERROR", "Failed to open temp file for write");
        return;
    }

    auto abortTempFile = [&]() {
        if (f) {
            f.close();
        }
        SD_FS.remove(tmpPath);
    };

    size_t writeBufUsed = 0;
    auto flushWriteBuf = [&]() -> bool {
        if (writeBufUsed == 0) {
            return true;
        }
        size_t written = f.write(writeBuf.get(), writeBufUsed);
        if (written != writeBufUsed) {
            return false;
        }
        writeBufUsed = 0;
        return true;
    };

    sendLine("OK READY");

    uint32_t bytesReceivedTotal = 0;
    uint32_t runningCrc = 0;
    char line[96];

    while (bytesReceivedTotal < totalSize) {
        if (!readLine(line, sizeof(line), CMD_TIMEOUT_MS)) {
            sendError("TIMEOUT", "Waiting for CHUNK line");
            abortTempFile();
            return;
        }

        if (line[0] == '\0') {
            continue;
        }

        if (strcmp(line, "ABORT") == 0) {
            abortTempFile();
            sendLine("OK ABORT");
            return;
        }

        uint32_t chunkSize = 0;
        uint32_t expectedChunkCrc = 0;
        int parsed = sscanf(line, "CHUNK %" SCNu32 " %" SCNx32, &chunkSize, &expectedChunkCrc);
        if (parsed < 1) {
            sendError("INVALID_CMD", "Expected CHUNK <size>");
            abortTempFile();
            return;
        }

        if (chunkSize == 0 || chunkSize > MAX_UPLOAD_CHUNK ||
            chunkSize > (totalSize - bytesReceivedTotal)) {
            sendError("INVALID_CMD", "Invalid chunk size");
            abortTempFile();
            return;
        }

        // Read raw bytes without busy-spinning the CPU
        if (!readExact(chunkBuf.get(), chunkSize, CMD_TIMEOUT_MS)) {
            sendError("TIMEOUT", "Chunk read incomplete");
            abortTempFile();
            return;
        }

        // Protocol v2: verify per-chunk CRC32 before committing to SD.
        // On mismatch, stay in the loop so the host can retry this chunk.
        if (parsed >= 2) {
            uint32_t actualChunkCrc = crc32_le(0, chunkBuf.get(), chunkSize);
            if (actualChunkCrc != expectedChunkCrc) {
                sendLine("ERR CHUNK_CRC %08" PRIx32 " %08" PRIx32, expectedChunkCrc, actualChunkCrc);
                continue;
            }
        }

        // Coalesce writes into 4 KB sector-aligned blocks for SD reliability & speed
        size_t offset = 0;
        while (offset < chunkSize) {
            size_t space = SD_WRITE_BUF_SIZE - writeBufUsed;
            size_t toCopy = std::min(space, static_cast<size_t>(chunkSize) - offset);
            memcpy(writeBuf.get() + writeBufUsed, chunkBuf.get() + offset, toCopy);
            writeBufUsed += toCopy;
            offset += toCopy;

            if (writeBufUsed == SD_WRITE_BUF_SIZE) {
                if (!flushWriteBuf()) {
                    sendError("IO_ERROR", "Disk write failed");
                    abortTempFile();
                    return;
                }
            }
        }

        runningCrc = crc32_le(runningCrc, chunkBuf.get(), chunkSize);
        bytesReceivedTotal += chunkSize;

        sendLine("OK CHUNK %" PRIu32, bytesReceivedTotal);
    }

    if (!flushWriteBuf()) {
        sendError("IO_ERROR", "Disk write failed on flush");
        abortTempFile();
        return;
    }

    // Wait for END <crc_hex> (ignoring stray empty lines)
    bool gotEndLine = false;
    while (readLine(line, sizeof(line), CMD_TIMEOUT_MS)) {
        if (line[0] == '\0') {
            continue;
        }
        gotEndLine = true;
        break;
    }

    if (!gotEndLine) {
        sendError("TIMEOUT", "Waiting for END");
        abortTempFile();
        return;
    }

    if (strcmp(line, "ABORT") == 0) {
        abortTempFile();
        sendLine("OK ABORT");
        return;
    }

    uint32_t expectedCrc = 0;
    if (sscanf(line, "END %" SCNx32, &expectedCrc) != 1) {
        sendError("INVALID_CMD", "Expected END <crc_hex>");
        abortTempFile();
        return;
    }

    f.flush();
    f.close();

    if (runningCrc != expectedCrc) {
        SD_FS.remove(tmpPath);
        sendLine("ERR CRC_MISMATCH %08" PRIx32 " %08" PRIx32, expectedCrc, runningCrc);
        return;
    }

    // Verify finalized file size on SD before committing
    File verify = SD_FS.open(tmpPath, FILE_READ);
    size_t actualSize = verify ? verify.size() : 0;
    if (verify) {
        verify.close();
    }
    if (actualSize != totalSize) {
        SD_FS.remove(tmpPath);
        sendError("IO_ERROR", "Written file size mismatch");
        return;
    }

    // Atomically swap temp file into place
    if (SD_FS.exists(path)) {
        if (!SD_FS.remove(path)) {
            SD_FS.remove(tmpPath);
            sendError("IO_ERROR", "Failed to replace existing file");
            return;
        }
    }
    if (!SD_FS.rename(tmpPath, path)) {
        SD_FS.remove(tmpPath);
        sendError("IO_ERROR", "Failed to finalize uploaded file");
        return;
    }

    sendLine("OK UPLOAD %08" PRIx32, runningCrc);
}

void SerialFileServer::handleDownload(const char* path) {
    File f = SD_FS.open(path, FILE_READ);
    if (!f) {
        sendError("NOT_FOUND", path);
        return;
    }
    if (f.isDirectory()) {
        sendError("IO_ERROR", "Path is a directory");
        f.close();
        return;
    }

    std::unique_ptr<uint8_t[]> buf(new (std::nothrow) uint8_t[CHUNK_SIZE]);
    if (!buf) {
        sendError("OOM", "Failed to allocate download buffer");
        f.close();
        return;
    }

    uint32_t totalSize = f.size();
    sendLine("OK DOWNLOAD %" PRIu32, totalSize);

    uint32_t bytesSentTotal = 0;
    uint32_t runningCrc = 0;

    while (bytesSentTotal < totalSize) {
        uint32_t chunkSize = std::min((uint32_t)CHUNK_SIZE, totalSize - bytesSentTotal);
        size_t readCount = f.read(buf.get(), chunkSize);
        if (readCount != chunkSize) {
            sendError("IO_ERROR", "File read failed");
            f.close();
            return;
        }

        sendLine("CHUNK %" PRIu32, chunkSize);
        size_t sent = 0;
        while (sent < chunkSize) {
            size_t n = Serial.write(buf.get() + sent, chunkSize - sent);
            if (n == 0) {
                f.close();
                return;
            }
            sent += n;
        }
        ensureTxDrained();

        runningCrc = crc32_le(runningCrc, buf.get(), chunkSize);
        bytesSentTotal += chunkSize;
        delay(1);
    }

    f.close();
    sendLine("END %08" PRIx32, runningCrc);
}

void SerialFileServer::handleMkdir(const char* path) {
    if (makeDirectory(path)) {
        sendLine("OK MKDIR");
    } else {
        sendError("IO_ERROR", "Mkdir failed");
    }
}

void SerialFileServer::handleInfo() {
    uint64_t total = 0, used = 0, freeBytes = 0;
    getSdSpace(total, used, freeBytes);

    // If total is STILL 0 but we know we're here, just fake a size so the UI doesn't think it's absent
    if (total == 0) total = 1000000000ULL;

    sendLine("OK INFO %llu %llu %llu",
             (unsigned long long)total,
             (unsigned long long)used,
             (unsigned long long)freeBytes);
}

bool SerialFileServer::makeDirectory(const char* path) {
    if (SD_FS.exists(path)) return true;

    char tmp[256];
    strncpy(tmp, path, sizeof(tmp) - 1);
    tmp[sizeof(tmp) - 1] = '\0';

    for (char* p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (!SD_FS.exists(tmp)) {
                SD_FS.mkdir(tmp);
            }
            *p = '/';
        }
    }
    return SD_FS.mkdir(tmp);
}

bool SerialFileServer::removeDirectoryRecursively(const char* path) {
    File dir = SD_FS.open(path);
    if (!dir || !dir.isDirectory()) {
        return false;
    }

    bool success = true;
    while (true) {
        File entry = dir.openNextFile();
        if (!entry) break;

        char fullPath[256];
        const char* name = entry.name();

        // Some ESP32 SD library versions return the full path in entry.name(), others just the basename.
        if (name[0] == '/') {
            snprintf(fullPath, sizeof(fullPath), "%s", name);
        } else {
            snprintf(fullPath, sizeof(fullPath), "%s/%s", path, name);
        }

        bool isDir = entry.isDirectory();
        entry.close();

        if (isDir) {
            if (!removeDirectoryRecursively(fullPath)) success = false;
        } else {
            if (!SD_FS.remove(fullPath)) success = false;
        }
    }
    dir.close();

    if (success) {
        return SD_FS.rmdir(path);
    }
    return false;
}

bool SerialFileServer::readLine(char* buf, size_t maxLen, uint32_t timeoutMs) {
    uint32_t start = millis();
    size_t idx = 0;

    while (millis() - start < timeoutMs) {
        if (Serial.available()) {
            char c = static_cast<char>(Serial.read());
            if (c == '\n') {
                buf[idx] = '\0';
                // Strip trailing \r if present
                if (idx > 0 && buf[idx - 1] == '\r') {
                    buf[idx - 1] = '\0';
                }
                return true;
            }
            if (idx < maxLen - 1) {
                buf[idx++] = c;
            }
        } else {
            // Short delay to yield CPU if waiting
            delay(1);
        }
    }
    return false;
}

bool SerialFileServer::readExact(uint8_t* buf, size_t len, uint32_t timeoutMs) {
    size_t got = 0;
    uint32_t lastActivity = millis();

    while (got < len) {
        int avail = Serial.available();
        if (avail > 0) {
            size_t toRead = std::min(static_cast<size_t>(avail), len - got);
            size_t n = Serial.read(buf + got, toRead);
            if (n > 0) {
                got += n;
                lastActivity = millis();
                continue;
            }
        }
        if (millis() - lastActivity >= timeoutMs) {
            return false;
        }
        delay(1);
    }
    return true;
}

void SerialFileServer::ensureTxDrained() {
#if defined(PLATFORM_ESP32) && defined(ARDUINO_USB_MODE) && ARDUINO_USB_MODE && \
    defined(ARDUINO_USB_CDC_ON_BOOT) && ARDUINO_USB_CDC_ON_BOOT && \
    defined(SOC_USB_SERIAL_JTAG_SUPPORTED) && SOC_USB_SERIAL_JTAG_SUPPORTED
    if (_txBufCapacity <= 0) {
        return;
    }
    // Fast path: in the common case, the HWCDC ISR drains tx_ring_buf into the
    // USB hardware FIFO immediately (0 ms overhead).
    if (Serial.availableForWrite() >= _txBufCapacity) {
        return;
    }
    // Give an in-flight USB IN transfer up to 3 ms to complete naturally.
    uint32_t start = millis();
    while (millis() - start < 3) {
        if (Serial.availableForWrite() >= _txBufCapacity) {
            return;
        }
        delay(1);
    }
    // Work around an ESP32 HWCDC TX ring-buffer stall race: HWCDC::write()
    // calls usb_serial_jtag_ll_txfifo_flush() before enabling SERIAL_IN_EMPTY,
    // so a stale SERIAL_IN_EMPTY status can enter the ISR while
    // txfifo_writable()==0 and clear the interrupt without draining
    // tx_ring_buf. Wait until the hardware FIFO is writable, then kick it via
    // Serial.flush() so replies are never stranded until CMD_TIMEOUT_MS.
    if (Serial.availableForWrite() < _txBufCapacity && HWCDC::isPlugged()) {
        uint32_t waitStart = millis();
        while (!usb_serial_jtag_ll_txfifo_writable() && (millis() - waitStart < 5)) {
            delay(1);
        }
        Serial.flush();
    }
#endif
}

void SerialFileServer::sendLine(const char* fmt, ...) {
    va_list args;
    va_start(args, fmt);
    char buf[256];
    int n = vsnprintf(buf, sizeof(buf) - 1, fmt, args);
    va_end(args);
    if (n < 0) return;
    size_t len = static_cast<size_t>(n);
    if (len > sizeof(buf) - 2) {
        len = sizeof(buf) - 2;
    }
    buf[len++] = '\n';
#if defined(PLATFORM_ESP32) && defined(ARDUINO_USB_MODE) && ARDUINO_USB_MODE && \
    defined(ARDUINO_USB_CDC_ON_BOOT) && ARDUINO_USB_CDC_ON_BOOT && \
    defined(SOC_USB_SERIAL_JTAG_SUPPORTED) && SOC_USB_SERIAL_JTAG_SUPPORTED
    const int availBefore = Serial.availableForWrite();
    if (availBefore > _txBufCapacity) {
        _txBufCapacity = availBefore;
    }
#endif
    Serial.write(reinterpret_cast<const uint8_t*>(buf), len);
    ensureTxDrained();
}

void SerialFileServer::sendError(const char* code, const char* detail) {
    if (detail) {
        sendLine("ERR %s %s", code, detail);
    } else {
        sendLine("ERR %s", code);
    }
}

#endif // PLATFORM_ESP32 || SERIAL_FILE_SERVER_TEST_HOST
