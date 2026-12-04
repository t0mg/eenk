#include "InkStoryManager.h"
#include <csetjmp>
#include <cstdio>
#include <cstring>
#include <new>

#ifdef PLATFORM_ESP32
#include <esp_random.h>
#include <bootloader_random.h>
#include <esp_timer.h>
#include <esp_heap_caps.h>

static uint32_t generateRandomSeed() {
    bootloader_random_enable();
    uint32_t seed = esp_random();
    bootloader_random_disable();
    seed ^= static_cast<uint32_t>(esp_timer_get_time());
    if (seed == 0) {
        seed = 1337;
    }
    return seed;
}
#else
#include <chrono>
#include <random>

static uint32_t generateRandomSeed() {
    std::random_device rd;
    uint32_t seed = rd();
    auto now = std::chrono::high_resolution_clock::now().time_since_epoch();
    uint64_t ns = std::chrono::duration_cast<std::chrono::nanoseconds>(now).count();
    seed ^= static_cast<uint32_t>(ns ^ (ns >> 32));
    if (seed == 0) {
        seed = 1337;
    }
    return seed;
}
#endif

InkStoryManager::InkStoryManager(IStorage& storage) : _storage(storage) {
}

InkStoryManager::~InkStoryManager() {
    freeSnapshot();
    if (_story) {
        delete _story;
        _story = nullptr;
    }
    if (_storyBuf) {
        _storage.freeBuffer(_storyBuf);
        _storyBuf = nullptr;
    }
    if (_mediaFile) {
        _mediaFile.close();
    }
}

#ifdef PLATFORM_NATIVE
bool InkStoryManager::loadStory(const char* path, StoryMetadata& outMeta, std::string& outStoryBase, std::string& outStoryDir) {
    std::size_t size = 0;
    _storyBuf = _storage.readFileBinary(path, &size);
    if (!_storyBuf || size == 0) {
        fprintf(stderr, "[InkStoryManager] Failed to read: %s\n", path);
        return false;
    }

    const unsigned char* dataToLoad = _storyBuf;
    std::size_t sizeToLoad = size;

    memset(&outMeta, 0, sizeof(outMeta));
    if (sizeToLoad >= 128 && StoryMetadata::hasHeader(_storyBuf, sizeToLoad)) {
        StoryMetadata::parse(_storyBuf, sizeToLoad, &outMeta);
        dataToLoad += 128;
        sizeToLoad -= 128;
    }

    _story = ink::runtime::story::from_binary(dataToLoad, sizeToLoad, false);
    if (!_story) {
        fprintf(stderr, "[InkStoryManager] story::from_binary() failed\n");
        _storage.freeBuffer(_storyBuf);
        _storyBuf = nullptr;
        return false;
    }

    if (!createFreshRunner()) {
        fprintf(stderr, "[InkStoryManager] createFreshRunner() failed\n");
        _storage.freeBuffer(_storyBuf);
        _storyBuf = nullptr;
        return false;
    }

    printf("[InkStoryManager] Story loaded — %zu bytes\n", size);
    eenk::parseStoryPath(path, outStoryBase, outStoryDir);
    return true;
}
#else
bool InkStoryManager::loadStory(const unsigned char* data, std::size_t size, const char* storyPath, StoryMetadata& outMeta, std::string& outStoryBase, std::string& outStoryDir) {
    const unsigned char* dataToLoad = data;
    std::size_t sizeToLoad = size;

    memset(&outMeta, 0, sizeof(outMeta));
    if (sizeToLoad >= 128 && StoryMetadata::hasHeader(dataToLoad, sizeToLoad)) {
        StoryMetadata::parse(dataToLoad, sizeToLoad, &outMeta);
        dataToLoad += 128;
        sizeToLoad -= 128;
    }

    _story = ink::runtime::story::from_binary(dataToLoad, sizeToLoad, false);
    if (!_story) {
        fprintf(stderr, "[InkStoryManager] story::from_binary() failed (mmap)\n");
        return false;
    }

    if (!createFreshRunner()) {
        fprintf(stderr, "[InkStoryManager] createFreshRunner() failed\n");
        return false;
    }

    printf("[InkStoryManager] Story loaded from memory — %zu bytes\n", size);
    eenk::parseStoryPath(storyPath, outStoryBase, outStoryDir);
    return true;
}
#endif

const unsigned char* InkStoryManager::createSnapshot(std::size_t* outLength) {
    freeSnapshot();
    if (!_runner)
        return nullptr;

    try {
        _currentSnapshot = _runner->create_snapshot();
    } catch (const std::bad_alloc&) {
        printf("[InkStoryManager] std::bad_alloc in create_snapshot! Insufficient contiguous heap.\n");
        _currentSnapshot = nullptr;
    } catch (...) {
        printf("[InkStoryManager] Unexpected exception in create_snapshot!\n");
        _currentSnapshot = nullptr;
    }

    if (_currentSnapshot) {
        *outLength = _currentSnapshot->get_data_len();
        return _currentSnapshot->get_data();
    }
    return nullptr;
}

void InkStoryManager::freeSnapshot() {
    if (_currentSnapshot) {
        delete _currentSnapshot;
        _currentSnapshot = nullptr;
    }
}

size_t InkStoryManager::computeSnapshotSize() const {
    if (!_runner)
        return 0;
    return _runner->compute_snapshot_size();
}

namespace {
class FileWriterAdapter : public ink::runtime::snapshot::writer {
    IFileWriter& _fw;
public:
    FileWriterAdapter(IFileWriter& fw) : _fw(fw) {}
    bool write(const void* data, ink::size_t len) override {
        return _fw.write(data, len);
    }
};
} // namespace

size_t InkStoryManager::streamSnapshotTo(IFileWriter& writer) {
    if (!_runner)
        return 0;
    FileWriterAdapter adapter(writer);
    size_t result = _runner->stream_snapshot_to(adapter);
    if (result == 0) {
        printf("[InkStoryManager] stream_snapshot_to returned 0!\n");
#ifdef PLATFORM_ESP32
        printf("[InkStoryManager] Heap stats: free=%u, largest_block=%u\n",
               (unsigned)heap_caps_get_free_size(MALLOC_CAP_8BIT),
               (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
#endif
    }
    return result;
}

void InkStoryManager::resetRunner() {
    _runner = nullptr;
    _globals = nullptr;
}

bool InkStoryManager::createFreshRunner() {
    return createFreshRunnerWithSeed(generateRandomSeed());
}

bool InkStoryManager::createFreshRunnerWithSeed(uint32_t seed) {
    resetRunner();
    if (!_story) {
        return false;
    }
    _globals = _story->new_globals();
    _runner = _story->new_runner(_globals);
    if (_runner) {
        _runner->set_rng_seed(seed);
        printf("[InkStoryManager] Runner initialized with seed: %lu\n", static_cast<unsigned long>(seed));
        return true;
    }
    return false;
}

bool InkStoryManager::loadSnapshot(const unsigned char* data, std::size_t length) {
    if (!_story)
        return false;

    // Release existing runner and globals before deserializing snapshot to maximize contiguous heap
    resetRunner();

    auto failAndRecover = [this]() {
        ink::g_ink_has_jmp_buf = false;
        createFreshRunner();
        return false;
    };

    ink::g_ink_has_jmp_buf = true;
    if (setjmp(ink::g_ink_jmp_buf) != 0) {
        printf("[InkStoryManager] RuntimeError loading snapshot: %s\n", ink::g_ink_last_error);
        return failAndRecover();
    }

    ink::runtime::snapshot* snap = ink::runtime::snapshot::from_binary(data, length, false);
    if (!snap) {
        return failAndRecover();
    }

    _globals = _story->new_globals_from_snapshot(*snap);
    if (!_globals) {
        printf("[InkStoryManager] Failed to load globals from snapshot\n");
        delete snap;
        return failAndRecover();
    }

    _runner = _story->new_runner_from_snapshot(*snap, _globals);
    if (!_runner) {
        printf("[InkStoryManager] Failed to load runner from snapshot\n");
        _globals = nullptr;
        delete snap;
        return failAndRecover();
    }

    delete snap;
    ink::g_ink_has_jmp_buf = false;
    return true;
}

namespace {
class SdFileReaderAdapter final : public eenk::IReader {
    SdFile& _file;
public:
    explicit SdFileReaderAdapter(SdFile& f) : _file(f) {}
    size_t read(void* dest, size_t size) override {
        return _file.read(static_cast<uint8_t*>(dest), size);
    }
    bool seek(size_t offset) override { return _file.seek(offset); }
    size_t tell() const override { return _file.position(); }
    size_t size() const override { return _file.size(); }
};
} // namespace

void InkStoryManager::loadMediaSidecar(bool hasMediaFlag, const char* storyPath) {
    _mediaIndex.clear();
    if (!hasMediaFlag || !storyPath || !storyPath[0])
        return;
    if (_mediaFile)
        _mediaFile.close();

    std::string mediaPath = eenk::mediaPathForStory(storyPath);
    _mediaFile = SDCardManager::getInstance().openFile(mediaPath.c_str());
    if (!_mediaFile) {
        printf("[InkStoryManager] Media sidecar expected but not found at %s\n", mediaPath.c_str());
        return;
    }

    SdFileReaderAdapter reader(_mediaFile);
    if (!_mediaIndex.load(reader)) {
        printf("[InkStoryManager] Media sidecar has invalid magic\n");
        return;
    }

    printf("[InkStoryManager] Loaded %zu media dictionary entries\n", _mediaIndex.size());
}

bool InkStoryManager::getImageMeta(const char* imagePath, ImageMeta& outMeta) const {
    return _mediaIndex.lookup(imagePath, outMeta);
}

int InkStoryManager::getImageHeight(const char* imagePath) const {
    return _mediaIndex.getImageHeight(imagePath);
}
