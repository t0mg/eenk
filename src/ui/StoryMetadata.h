// eenk — StoryMetadata
// 128-byte header prepended to ink .bin files.
// Allows the Library to display rich metadata (title, author) without
// loading the full story into memory.
#pragma once
#include <cstdint>
#include <cstring>
#include <eenk/EenkMeta.h>

// eenk binary header prepended to ink .bin files.
// Inherits layout and freestanding parsers from eenk::StoryMetadata (128 bytes)
// and adds the ESP32 SD-card helper.
struct StoryMetadata : public eenk::StoryMetadata {
    static bool parse(const uint8_t* buf, size_t bufLen, StoryMetadata* out) {
        return eenk::StoryMetadata::parse(buf, bufLen, static_cast<eenk::StoryMetadata*>(out));
    }

    static bool hasHeader(const uint8_t* buf, size_t bufLen) {
        return eenk::StoryMetadata::hasHeader(buf, bufLen);
    }

    // Read metadata from an SD file without loading the whole file.
    // path: SD card path like "/eenk/story.bin"
    // Returns true on success.
    static bool readFromSD(const char* path, StoryMetadata* out);

    // Generate a collision-free save file path under /.eenk_saves/
    static void getSavePath(const char* storyPath, char* outSavePath, size_t maxLen);
};

static_assert(sizeof(StoryMetadata) == StoryMetadata::SIZE,
              "StoryMetadata must be exactly 128 bytes");
