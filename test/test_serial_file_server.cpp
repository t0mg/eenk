#ifdef PLATFORM_NATIVE

#include <algorithm>
#include <cinttypes>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <deque>
#include <functional>
#include <map>
#include <memory>
#include <new>
#include <set>
#include <string>
#include <vector>
#include <unity.h>

// ── Isolated host test harness for SerialFileServer.cpp ───────────────────────
// Compiles the real SerialFileServer implementation against an in-memory mock
// Serial stream, virtual SD_FS, simulated clock, and ESP32-identical crc32_le.
namespace serial_test_env {

// Simulated clock so timeout tests complete instantaneously and deterministically
static uint32_t g_millis = 1000;
static std::function<void(uint32_t)> g_onDelay;

inline uint32_t millis() { return g_millis; }
inline void delay(uint32_t ms) {
    g_millis += ms;
    if (g_onDelay) {
        g_onDelay(g_millis);
    }
}

// Exact ESP32 <rom/crc.h> crc32_le implementation (polynomial 0xEDB88320)
inline uint32_t crc32_le(uint32_t crc, const uint8_t* buf, uint32_t len) {
    crc = ~crc;
    for (uint32_t i = 0; i < len; ++i) {
        crc ^= buf[i];
        for (int bit = 0; bit < 8; ++bit) {
            crc = (crc & 1) ? ((crc >> 1) ^ 0xEDB88320u) : (crc >> 1);
        }
    }
    return ~crc;
}

class MockSerialPort {
public:
    std::deque<uint8_t> rx;
    std::vector<uint8_t> tx;
    int flushCount = 0;

    void reset() {
        rx.clear();
        tx.clear();
        flushCount = 0;
    }

    void feed(const std::string& s) {
        for (unsigned char c : s) {
            rx.push_back(c);
        }
    }

    void feedBytes(const uint8_t* data, size_t len) {
        for (size_t i = 0; i < len; ++i) {
            rx.push_back(data[i]);
        }
    }

    std::string txString() const {
        return std::string(tx.begin(), tx.end());
    }

    std::vector<std::string> txLines() const {
        std::vector<std::string> lines;
        std::string cur;
        for (uint8_t b : tx) {
            if (b == '\n') {
                lines.push_back(cur);
                cur.clear();
            } else if (b != '\r') {
                cur.push_back(static_cast<char>(b));
            }
        }
        if (!cur.empty()) {
            lines.push_back(cur);
        }
        return lines;
    }

    int available() const { return static_cast<int>(rx.size()); }

    int read() {
        if (rx.empty()) return -1;
        uint8_t b = rx.front();
        rx.pop_front();
        return b;
    }

    size_t read(uint8_t* buf, size_t len) {
        size_t n = std::min(len, rx.size());
        for (size_t i = 0; i < n; ++i) {
            buf[i] = rx.front();
            rx.pop_front();
        }
        return n;
    }

    size_t write(const uint8_t* buf, size_t len) {
        tx.insert(tx.end(), buf, buf + len);
        return len;
    }

    size_t println(const char* s) {
        size_t len = std::strlen(s);
        write(reinterpret_cast<const uint8_t*>(s), len);
        uint8_t nl = '\n';
        write(&nl, 1);
        return len + 1;
    }

    void flush() { flushCount++; }
};

static MockSerialPort Serial;

// Minimal in-memory SD_FS mock matching Arduino FS / File APIs used by SerialFileServer
enum { FILE_READ = 0, FILE_WRITE = 1 };

class MockSdFs;

class File {
public:
    File() = default;
    File(MockSdFs* fs, const std::string& path, bool isDir, bool writable)
        : _fs(fs), _path(path), _isDir(isDir), _writable(writable), _valid(true) {}

    explicit operator bool() const { return _valid; }
    bool isDirectory() const { return _valid && _isDir; }
    const char* name() const { return _path.c_str(); }

    size_t size() const;
    size_t write(const uint8_t* buf, size_t len);
    size_t read(uint8_t* buf, size_t len);
    void flush();
    void close() { _valid = false; }
    File openNextFile();

private:
    MockSdFs* _fs = nullptr;
    std::string _path;
    bool _isDir = false;
    bool _writable = false;
    bool _valid = false;
    size_t _pos = 0;
    size_t _dirIdx = 0;
    std::vector<std::string> _dirEntries;
    bool _dirLoaded = false;
};

class MockSdFs {
public:
    std::set<std::string> dirs;
    std::map<std::string, std::vector<uint8_t>> files;

    uint64_t totalBytesVal = 16ULL * 1024 * 1024 * 1024;
    uint64_t cardSizeVal = 16ULL * 1024 * 1024 * 1024;
    uint64_t usedBytesVal = 100ULL * 1024 * 1024;
    bool useRealFileSizes = false;

    int failWriteAfterCalls = -1; // >= 0: fail f.write() after N successful calls
    int writeCallCount = 0;
    std::vector<size_t> writeCallSizes;

    void reset() {
        dirs.clear();
        files.clear();
        dirs.insert("/");
        totalBytesVal = 16ULL * 1024 * 1024 * 1024;
        cardSizeVal = 16ULL * 1024 * 1024 * 1024;
        usedBytesVal = 100ULL * 1024 * 1024;
        useRealFileSizes = false;
        failWriteAfterCalls = -1;
        writeCallCount = 0;
        writeCallSizes.clear();
    }

    uint64_t totalBytes() const { return totalBytesVal; }
    uint64_t cardSize() const { return cardSizeVal; }
    uint64_t usedBytes() const { return usedBytesVal; }

    bool exists(const char* path) const {
        std::string p(path);
        return dirs.count(p) > 0 || files.count(p) > 0;
    }

    bool mkdir(const char* path) {
        dirs.insert(std::string(path));
        return true;
    }

    bool rmdir(const char* path) {
        std::string p(path);
        return dirs.erase(p) > 0;
    }

    bool remove(const char* path) {
        std::string p(path);
        return files.erase(p) > 0;
    }

    bool rename(const char* from, const char* to) {
        std::string src(from), dst(to);
        auto it = files.find(src);
        if (it == files.end()) return false;
        files[dst] = std::move(it->second);
        files.erase(it);
        return true;
    }

    File open(const char* path, int mode = FILE_READ) {
        std::string p(path);
        if (mode == FILE_WRITE) {
            files[p] = {};
            return File(this, p, false, true);
        }
        if (dirs.count(p) > 0) {
            return File(this, p, true, false);
        }
        if (files.count(p) > 0) {
            return File(this, p, false, false);
        }
        return File();
    }
};

static MockSdFs SD_FS;

inline size_t File::size() const {
    if (!_valid || _isDir || !_fs) return 0;
    auto it = _fs->files.find(_path);
    return (it == _fs->files.end()) ? 0 : it->second.size();
}

inline size_t File::write(const uint8_t* buf, size_t len) {
    if (!_valid || !_writable || !_fs) return 0;
    if (_fs->failWriteAfterCalls >= 0 && _fs->writeCallCount >= _fs->failWriteAfterCalls) {
        return 0;
    }
    _fs->writeCallCount++;
    _fs->writeCallSizes.push_back(len);
    auto& vec = _fs->files[_path];
    vec.insert(vec.end(), buf, buf + len);
    _pos = vec.size();
    return len;
}

inline size_t File::read(uint8_t* buf, size_t len) {
    if (!_valid || _isDir || !_fs) return 0;
    auto it = _fs->files.find(_path);
    if (it == _fs->files.end() || _pos >= it->second.size()) return 0;
    size_t avail = it->second.size() - _pos;
    size_t n = std::min(len, avail);
    std::memcpy(buf, it->second.data() + _pos, n);
    _pos += n;
    return n;
}

inline void File::flush() {}

inline File File::openNextFile() {
    if (!_valid || !_isDir || !_fs) return File();
    if (!_dirLoaded) {
        _dirLoaded = true;
        std::string prefix = (_path == "/") ? "/" : (_path + "/");
        for (const auto& d : _fs->dirs) {
            if (d.size() > prefix.size() && d.compare(0, prefix.size(), prefix) == 0) {
                std::string rest = d.substr(prefix.size());
                if (rest.find('/') == std::string::npos) {
                    _dirEntries.push_back(d);
                }
            }
        }
        for (const auto& kv : _fs->files) {
            const auto& f = kv.first;
            if (f.size() > prefix.size() && f.compare(0, prefix.size(), prefix) == 0) {
                std::string rest = f.substr(prefix.size());
                if (rest.find('/') == std::string::npos) {
                    _dirEntries.push_back(f);
                }
            }
        }
    }
    if (_dirIdx >= _dirEntries.size()) return File();
    const std::string& nextPath = _dirEntries[_dirIdx++];
    bool isDir = _fs->dirs.count(nextPath) > 0;
    return File(_fs, nextPath, isDir, false);
}

#define SERIAL_FILE_SERVER_TEST_HOST 1
#include "../src/serial/SerialFileServer.cpp"
#undef SERIAL_FILE_SERVER_TEST_HOST

// ── Test helpers ─────────────────────────────────────────────────────────────

static void resetEnv() {
    g_millis = 1000;
    g_onDelay = nullptr;
    Serial.reset();
    SD_FS.reset();
}

static std::vector<uint8_t> makeTestPayload(size_t len, uint32_t seed) {
    std::vector<uint8_t> out(len);
    uint32_t x = seed;
    for (size_t i = 0; i < len; ++i) {
        x = x * 1664525u + 1013904223u;
        out[i] = static_cast<uint8_t>((x >> 24) & 0xFF);
    }
    return out;
}

static void feedV2Upload(const std::string& path, const std::vector<uint8_t>& data,
                         size_t chunkSize = 1024) {
    char hdr[320];
    std::snprintf(hdr, sizeof(hdr), "UPLOAD %s %u\n", path.c_str(), (unsigned)data.size());
    Serial.feed(hdr);

    uint32_t runningCrc = 0;
    for (size_t off = 0; off < data.size(); off += chunkSize) {
        size_t len = std::min(chunkSize, data.size() - off);
        uint32_t chunkCrc = crc32_le(0, data.data() + off, static_cast<uint32_t>(len));
        std::snprintf(hdr, sizeof(hdr), "CHUNK %u %08x\n", (unsigned)len, (unsigned)chunkCrc);
        Serial.feed(hdr);
        Serial.feedBytes(data.data() + off, len);
        runningCrc = crc32_le(runningCrc, data.data() + off, static_cast<uint32_t>(len));
    }

    std::snprintf(hdr, sizeof(hdr), "END %08x\n", (unsigned)runningCrc);
    Serial.feed(hdr);
}

static bool hasLineStartingWith(const std::vector<std::string>& lines, const std::string& prefix) {
    for (const auto& l : lines) {
        if (l.rfind(prefix, 0) == 0) return true;
    }
    return false;
}

} // namespace serial_test_env

// ── Unity test cases ─────────────────────────────────────────────────────────

void test_serial_server_sync_before_onconnect_and_reconnect() {
    using namespace serial_test_env;
    resetEnv();

    // Non-sync noise must return false and drain RX
    SerialFileServer server;
    Serial.feed("AT\r\n");
    TEST_ASSERT_FALSE(server.poll());
    TEST_ASSERT_EQUAL_INT(0, Serial.available());

    // Leading garbage before EENK_SYNC should still match, and OK EENK MUST
    // already be in TX *before* onConnect() runs (so slow e-ink refresh never
    // starves tight client sync timeouts).
    bool onConnectCalled = false;
    bool okEenkAlreadySentBeforeOnConnect = false;
    server.onConnect = [&]() {
        onConnectCalled = true;
        auto lines = Serial.txLines();
        okEenkAlreadySentBeforeOnConnect = hasLineStartingWith(lines, "OK EENK 2 ");
    };

    Serial.feed("noiseEENK_SYNC\n");
    // Re-syncing while already in command mode must also reply OK EENK 2 ...
    Serial.feed("EENK_SYNC\n");
    Serial.feed("DISCONNECT\n");

    TEST_ASSERT_TRUE(server.poll());
    TEST_ASSERT_TRUE(onConnectCalled);
    TEST_ASSERT_TRUE(okEenkAlreadySentBeforeOnConnect);
    TEST_ASSERT_GREATER_OR_EQUAL_INT(1, Serial.flushCount);

    auto lines = Serial.txLines();
    int okEenkCount = 0;
    for (const auto& l : lines) {
        if (l.rfind("OK EENK 2 ", 0) == 0) okEenkCount++;
    }
    TEST_ASSERT_EQUAL_INT(2, okEenkCount);
    TEST_ASSERT_TRUE(hasLineStartingWith(lines, "OK BYE"));
}

void test_serial_server_upload_v2_coalesced_writes() {
    using namespace serial_test_env;
    resetEnv();

    SerialFileServer server;
    // 10,500 bytes -> exercises two 4096 B flushes + one 2308 B tail flush
    auto payload = makeTestPayload(10500, 12345);
    uint32_t expectedCrc = crc32_le(0, payload.data(), static_cast<uint32_t>(payload.size()));

    Serial.feed("EENK_SYNC\n");
    feedV2Upload("/stories/lone_wolf_1/story.media", payload, 512);
    Serial.feed("DISCONNECT\n");

    TEST_ASSERT_TRUE(server.poll());

    // File must exist with exact contents and no leftover temp file
    TEST_ASSERT_TRUE(SD_FS.exists("/stories/lone_wolf_1/story.media"));
    TEST_ASSERT_FALSE(SD_FS.exists("/stories/lone_wolf_1/.eenk_upload.tmp"));
    const auto& stored = SD_FS.files["/stories/lone_wolf_1/story.media"];
    TEST_ASSERT_EQUAL_UINT32(payload.size(), stored.size());
    TEST_ASSERT_EQUAL_UINT8_ARRAY(payload.data(), stored.data(), payload.size());

    // Verify 4 KB write coalescing: 21 chunks of 512 B should produce only 3 f.write() calls (4096, 4096, 2308)
    TEST_ASSERT_EQUAL_UINT32(3, SD_FS.writeCallSizes.size());
    TEST_ASSERT_EQUAL_UINT32(4096, SD_FS.writeCallSizes[0]);
    TEST_ASSERT_EQUAL_UINT32(4096, SD_FS.writeCallSizes[1]);
    TEST_ASSERT_EQUAL_UINT32(2308, SD_FS.writeCallSizes[2]);

    char expectedFinal[32];
    std::snprintf(expectedFinal, sizeof(expectedFinal), "OK UPLOAD %08x", (unsigned)expectedCrc);
    TEST_ASSERT_TRUE(hasLineStartingWith(Serial.txLines(), expectedFinal));
}

void test_serial_server_upload_v1_legacy_compat() {
    using namespace serial_test_env;
    resetEnv();

    SerialFileServer server;
    auto payload = makeTestPayload(1000, 77);
    uint32_t expectedCrc = crc32_le(0, payload.data(), static_cast<uint32_t>(payload.size()));

    Serial.feed("EENK_SYNC\n");
    Serial.feed("UPLOAD /stories/legacy/story.bin 1000\n");
    for (size_t off = 0; off < payload.size(); off += 128) {
        size_t len = std::min<size_t>(128, payload.size() - off);
        char hdr[32];
        std::snprintf(hdr, sizeof(hdr), "CHUNK %u\n", (unsigned)len);
        Serial.feed(hdr);
        Serial.feedBytes(payload.data() + off, len);
    }
    char endLine[32];
    std::snprintf(endLine, sizeof(endLine), "END %08x\n", (unsigned)expectedCrc);
    Serial.feed(endLine);
    Serial.feed("DISCONNECT\n");

    TEST_ASSERT_TRUE(server.poll());
    TEST_ASSERT_TRUE(SD_FS.exists("/stories/legacy/story.bin"));
    const auto& stored = SD_FS.files["/stories/legacy/story.bin"];
    TEST_ASSERT_EQUAL_UINT32(payload.size(), stored.size());
    TEST_ASSERT_EQUAL_UINT8_ARRAY(payload.data(), stored.data(), payload.size());
}

void test_serial_server_chunk_crc_retry_recovers() {
    using namespace serial_test_env;
    resetEnv();

    SerialFileServer server;
    auto payload = makeTestPayload(1024, 999);
    uint32_t expectedCrc = crc32_le(0, payload.data(), static_cast<uint32_t>(payload.size()));

    Serial.feed("EENK_SYNC\n");
    Serial.feed("UPLOAD /stories/retry/story.bin 1024\n");

    // Chunk 1 (bytes 0..511): valid
    uint32_t crc1 = crc32_le(0, payload.data(), 512);
    char hdr[64];
    std::snprintf(hdr, sizeof(hdr), "CHUNK 512 %08x\n", (unsigned)crc1);
    Serial.feed(hdr);
    Serial.feedBytes(payload.data(), 512);

    // Chunk 2 (bytes 512..1023): first attempt corrupted (bit flip), then retransmitted cleanly
    uint32_t crc2 = crc32_le(0, payload.data() + 512, 512);
    auto corrupted = std::vector<uint8_t>(payload.begin() + 512, payload.end());
    corrupted[10] ^= 0x55;
    std::snprintf(hdr, sizeof(hdr), "CHUNK 512 %08x\n", (unsigned)crc2);
    Serial.feed(hdr);
    Serial.feedBytes(corrupted.data(), 512);

    // Retransmit valid chunk 2
    Serial.feed(hdr);
    Serial.feedBytes(payload.data() + 512, 512);

    std::snprintf(hdr, sizeof(hdr), "END %08x\n", (unsigned)expectedCrc);
    Serial.feed(hdr);
    Serial.feed("DISCONNECT\n");

    TEST_ASSERT_TRUE(server.poll());
    auto lines = Serial.txLines();
    TEST_ASSERT_TRUE(hasLineStartingWith(lines, "ERR CHUNK_CRC "));
    char expectedFinal[32];
    std::snprintf(expectedFinal, sizeof(expectedFinal), "OK UPLOAD %08x", (unsigned)expectedCrc);
    TEST_ASSERT_TRUE(hasLineStartingWith(lines, expectedFinal));

    const auto& stored = SD_FS.files["/stories/retry/story.bin"];
    TEST_ASSERT_EQUAL_UINT32(payload.size(), stored.size());
    TEST_ASSERT_EQUAL_UINT8_ARRAY(payload.data(), stored.data(), payload.size());
}

void test_serial_server_abort_and_crc_mismatch_preserve_existing_file() {
    using namespace serial_test_env;
    resetEnv();

    // Seed an existing valid story file (simulates retrying lonewolf03!)
    SD_FS.mkdir("/stories");
    SD_FS.mkdir("/stories/lw3");
    auto original = makeTestPayload(512, 42);
    SD_FS.files["/stories/lw3/story.bin"] = original;

    auto replacement = makeTestPayload(1024, 84);

    SerialFileServer server;
    Serial.feed("EENK_SYNC\n");

    // Attempt 1: send 1 chunk then ABORT
    Serial.feed("UPLOAD /stories/lw3/story.bin 1024\n");
    uint32_t c1 = crc32_le(0, replacement.data(), 512);
    char hdr[64];
    std::snprintf(hdr, sizeof(hdr), "CHUNK 512 %08x\n", (unsigned)c1);
    Serial.feed(hdr);
    Serial.feedBytes(replacement.data(), 512);
    Serial.feed("ABORT\n");

    // Attempt 2: complete chunks but send wrong END CRC
    Serial.feed("UPLOAD /stories/lw3/story.bin 1024\n");
    Serial.feed(hdr);
    Serial.feedBytes(replacement.data(), 512);
    uint32_t c2 = crc32_le(0, replacement.data() + 512, 512);
    std::snprintf(hdr, sizeof(hdr), "CHUNK 512 %08x\n", (unsigned)c2);
    Serial.feed(hdr);
    Serial.feedBytes(replacement.data() + 512, 512);
    Serial.feed("END deadbeef\n");

    Serial.feed("DISCONNECT\n");

    TEST_ASSERT_TRUE(server.poll());

    auto lines = Serial.txLines();
    TEST_ASSERT_TRUE(hasLineStartingWith(lines, "OK ABORT"));
    TEST_ASSERT_TRUE(hasLineStartingWith(lines, "ERR CRC_MISMATCH "));

    // Original file MUST still exist and be 100% unchanged; no temp file left behind
    TEST_ASSERT_FALSE(SD_FS.exists("/stories/lw3/.eenk_upload.tmp"));
    TEST_ASSERT_TRUE(SD_FS.exists("/stories/lw3/story.bin"));
    const auto& stored = SD_FS.files["/stories/lw3/story.bin"];
    TEST_ASSERT_EQUAL_UINT32(original.size(), stored.size());
    TEST_ASSERT_EQUAL_UINT8_ARRAY(original.data(), stored.data(), original.size());
}

void test_serial_server_disk_errors_and_space_checks() {
    using namespace serial_test_env;
    resetEnv();

    SerialFileServer server;

    // 1) Insufficient space -> ERR_NOSPACE
    SD_FS.totalBytesVal = 10000;
    SD_FS.usedBytesVal = 9500; // only 500 B free
    Serial.feed("EENK_SYNC\n");
    Serial.feed("UPLOAD /stories/big/story.bin 2048\n");
    Serial.feed("DISCONNECT\n");
    TEST_ASSERT_TRUE(server.poll());
    TEST_ASSERT_TRUE(hasLineStartingWith(Serial.txLines(), "ERR_NOSPACE"));
    TEST_ASSERT_FALSE(SD_FS.exists("/stories/big/.eenk_upload.tmp"));

    // 2) Transient totalBytes() == 0 must NOT falsely reject upload with ERR_NOSPACE
    resetEnv();
    SD_FS.totalBytesVal = 0;
    SD_FS.cardSizeVal = 0;
    SD_FS.usedBytesVal = 0;
    auto small = makeTestPayload(256, 3);
    Serial.feed("EENK_SYNC\n");
    feedV2Upload("/stories/ok/story.bin", small, 256);
    Serial.feed("DISCONNECT\n");
    TEST_ASSERT_TRUE(server.poll());
    TEST_ASSERT_TRUE(SD_FS.exists("/stories/ok/story.bin"));

    // 3) Disk write failure mid-upload -> ERR IO_ERROR + cleanup temp file
    resetEnv();
    SD_FS.failWriteAfterCalls = 1; // fail on 2nd 4KB flush
    auto big = makeTestPayload(9000, 19);
    Serial.feed("EENK_SYNC\n");
    feedV2Upload("/stories/fail/story.bin", big, 1024);
    Serial.feed("DISCONNECT\n");
    TEST_ASSERT_TRUE(server.poll());
    TEST_ASSERT_TRUE(hasLineStartingWith(Serial.txLines(), "ERR IO_ERROR Disk write failed"));
    TEST_ASSERT_FALSE(SD_FS.exists("/stories/fail/.eenk_upload.tmp"));
    TEST_ASSERT_FALSE(SD_FS.exists("/stories/fail/story.bin"));
}

void test_serial_server_spaces_in_path_list_download_delete() {
    using namespace serial_test_env;
    resetEnv();

    // Seed a dotfile that LIST must hide, plus a cache folder DELETE must clean up
    SD_FS.mkdir("/books");
    SD_FS.files["/books/.eenk_upload.tmp"] = {1, 2, 3};
    SD_FS.mkdir("/.eenk_cache");
    SD_FS.mkdir("/.eenk_cache/My Cool Book");
    SD_FS.files["/.eenk_cache/My Cool Book/page0.bin"] = {9, 9};

    auto epub = makeTestPayload(600, 314);
    uint32_t expectedCrc = crc32_le(0, epub.data(), static_cast<uint32_t>(epub.size()));

    SerialFileServer server;
    Serial.feed("EENK_SYNC\n");
    feedV2Upload("/books/My Cool Book.epub", epub, 512);
    Serial.feed("LIST /books\n");
    Serial.feed("INFO\n");
    Serial.feed("DOWNLOAD /books/My Cool Book.epub\n");
    Serial.feed("DELETE /books/My Cool Book.epub\n");
    Serial.feed("DISCONNECT\n");

    TEST_ASSERT_TRUE(server.poll());

    auto lines = Serial.txLines();
    TEST_ASSERT_TRUE(hasLineStartingWith(lines, "FILE F 600 My Cool Book.epub"));
    TEST_ASSERT_FALSE(hasLineStartingWith(lines, "FILE F 3 .eenk_upload.tmp"));
    TEST_ASSERT_TRUE(hasLineStartingWith(lines, "OK INFO "));
    TEST_ASSERT_TRUE(hasLineStartingWith(lines, "OK DOWNLOAD 600"));

    // Verify exact binary DOWNLOAD framing: "OK DOWNLOAD 600\nCHUNK 600\n" + raw 600 bytes + "END <crc>\n"
    std::string rawTx = Serial.txString();
    std::string dlMarker = "OK DOWNLOAD 600\nCHUNK 600\n";
    size_t dlPos = rawTx.find(dlMarker);
    TEST_ASSERT_TRUE(dlPos != std::string::npos);
    size_t dataStart = dlPos + dlMarker.size();
    TEST_ASSERT_TRUE(dataStart + epub.size() <= rawTx.size());
    TEST_ASSERT_EQUAL_UINT8_ARRAY(
        epub.data(),
        reinterpret_cast<const uint8_t*>(rawTx.data() + dataStart),
        epub.size());
    char expectedEnd[32];
    std::snprintf(expectedEnd, sizeof(expectedEnd), "END %08x\n", (unsigned)expectedCrc);
    TEST_ASSERT_EQUAL_STRING_LEN(expectedEnd, rawTx.data() + dataStart + epub.size(), std::strlen(expectedEnd));

    TEST_ASSERT_TRUE(hasLineStartingWith(lines, "OK DELETE"));

    // Both the book and its /.eenk_cache/<stem> directory must be deleted
    TEST_ASSERT_FALSE(SD_FS.exists("/books/My Cool Book.epub"));
    TEST_ASSERT_FALSE(SD_FS.exists("/.eenk_cache/My Cool Book"));
}

void test_serial_server_timeout_blank_lines_and_invalid_chunk_size() {
    using namespace serial_test_env;
    resetEnv();

    SerialFileServer server;
    Serial.feed("EENK_SYNC\n");
    // Blank lines must be ignored without emitting ERR INVALID_CMD
    Serial.feed("\n\r\n");

    // 1) Invalid chunk size exceeding remaining totalSize -> ERR INVALID_CMD + cleanup
    Serial.feed("UPLOAD /stories/bad/story.bin 100\n");
    Serial.feed("CHUNK 200\n");

    // 2) Truncated chunk -> triggers readExact timeout via simulated clock, then
    //    g_onDelay feeds INFO + DISCONNECT so server proves it recovered cleanly.
    Serial.feed("UPLOAD /stories/stall/story.bin 200\n");
    Serial.feed("CHUNK 200\n");
    uint8_t partial[10] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};
    Serial.feedBytes(partial, sizeof(partial));

    bool fedRecovery = false;
    g_onDelay = [&](uint32_t now) {
        // After 10 s CMD_TIMEOUT_MS has fired and handleUpload returned to runCommandLoop
        if (!fedRecovery && now > 12000) {
            fedRecovery = true;
            Serial.feed("INFO\nDISCONNECT\n");
        }
    };

    TEST_ASSERT_TRUE(server.poll());

    auto lines = Serial.txLines();
    TEST_ASSERT_TRUE(hasLineStartingWith(lines, "ERR INVALID_CMD Invalid chunk size"));
    TEST_ASSERT_TRUE(hasLineStartingWith(lines, "ERR TIMEOUT Chunk read incomplete"));
    TEST_ASSERT_TRUE(hasLineStartingWith(lines, "OK INFO "));
    TEST_ASSERT_TRUE(hasLineStartingWith(lines, "OK BYE"));
    TEST_ASSERT_FALSE(SD_FS.exists("/stories/bad/.eenk_upload.tmp"));
    TEST_ASSERT_FALSE(SD_FS.exists("/stories/stall/.eenk_upload.tmp"));
}

#endif // PLATFORM_NATIVE
