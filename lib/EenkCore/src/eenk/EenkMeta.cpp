#include "EenkMeta.h"

#include <cstdio>
#include <cstring>

namespace eenk {

namespace {

bool asciiCaseEquals(const char* a, const char* b) {
  if (!a || !b) return false;
  while (*a && *b) {
    char ca = (*a >= 'A' && *a <= 'Z') ? static_cast<char>(*a + ('a' - 'A')) : *a;
    char cb = (*b >= 'A' && *b <= 'Z') ? static_cast<char>(*b + ('a' - 'A')) : *b;
    if (ca != cb) return false;
    ++a;
    ++b;
  }
  return *a == '\0' && *b == '\0';
}

const char* findLastSep(const char* str, size_t len) {
  const char* last = nullptr;
  for (size_t i = 0; i < len; ++i) {
    if (str[i] == '/' || str[i] == '\\') {
      last = str + i;
    }
  }
  return last;
}

uint32_t readLe32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) |
         (static_cast<uint32_t>(p[2]) << 16) | (static_cast<uint32_t>(p[3]) << 24);
}

}  // namespace

bool StoryMetadata::parse(const uint8_t* buf, size_t bufLen, StoryMetadata* out) {
  if (!buf || !out || bufLen < SIZE) return false;
  StoryMetadata tmp;
  std::memcpy(&tmp, buf, SIZE);
  if (tmp.magic != MAGIC || tmp.version != VERSION) return false;
  tmp.title[sizeof(tmp.title) - 1] = '\0';
  tmp.author[sizeof(tmp.author) - 1] = '\0';
  if (tmp.fontNameLen > 15) tmp.fontNameLen = 0;
  *out = tmp;
  return true;
}

bool StoryMetadata::hasHeader(const uint8_t* buf, size_t bufLen) {
  if (!buf || bufLen < 8) return false;
  uint32_t m = 0;
  uint16_t v = 0;
  std::memcpy(&m, buf, sizeof(m));
  std::memcpy(&v, buf + 4, sizeof(v));
  return m == MAGIC && v == VERSION;
}

void StoryMetadata::getSavePath(const char* storyBinPath, char* outSavePath, size_t maxLen) {
  if (!storyBinPath || !outSavePath || maxLen == 0) return;

  size_t fullLen = std::strlen(storyBinPath);
  const char* lastSep = findLastSep(storyBinPath, fullLen);
  const char* baseName = lastSep ? lastSep + 1 : storyBinPath;

  const char* saveStem = baseName;
  char folderName[128] = {0};

  if (lastSep && lastSep > storyBinPath) {
    size_t dirLen = static_cast<size_t>(lastSep - storyBinPath);
    while (dirLen > 0 && (storyBinPath[dirLen - 1] == '/' || storyBinPath[dirLen - 1] == '\\')) {
      dirLen--;
    }

    if (dirLen > 0) {
      const char* prevSep = findLastSep(storyBinPath, dirLen);
      const char* folderStart = prevSep ? prevSep + 1 : storyBinPath;
      size_t folderLen = static_cast<size_t>((storyBinPath + dirLen) - folderStart);

      if (folderLen > 0 && folderLen < sizeof(folderName)) {
        std::memcpy(folderName, folderStart, folderLen);
        folderName[folderLen] = '\0';

        if (!asciiCaseEquals(folderName, "stories")) {
          saveStem = folderName;
        }
      }
    }
  }

  std::snprintf(outSavePath, maxLen, "/.eenk_saves/%s.sav", saveStem);
}

void parseStoryPath(const char* storyPath, std::string& outBase, std::string& outDir) {
  outBase.clear();
  outDir.clear();
  if (!storyPath || !storyPath[0]) return;

  size_t fullLen = std::strlen(storyPath);
  const char* lastSep = findLastSep(storyPath, fullLen);
  if (lastSep) {
    outDir.assign(storyPath, static_cast<size_t>(lastSep - storyPath));
  }

  const char* fname = lastSep ? lastSep + 1 : storyPath;
  const char* dot = std::strrchr(fname, '.');
  if (dot && dot > fname) {
    outBase.assign(fname, static_cast<size_t>(dot - fname));
  } else {
    outBase.assign(fname);
  }
}

std::string mediaPathForStory(const char* storyPath) {
  if (!storyPath || !storyPath[0]) return {};
  std::string path(storyPath);
  size_t lastSep = path.find_last_of("/\\");
  size_t lastDot = path.rfind('.');
  if (lastDot != std::string::npos && (lastSep == std::string::npos || lastDot > lastSep)) {
    path.replace(lastDot, path.size() - lastDot, ".media");
  } else {
    path += ".media";
  }
  return path;
}

bool MediaIndex::load(IReader& reader) {
  _entries.clear();
  if (!reader.seek(0)) return false;

  uint8_t header[8];
  if (reader.read(header, 8) != 8) return false;
  if (std::memcmp(header, "ENKM", 4) != 0) return false;

  uint32_t count = readLe32(header + 4);
  if (count > kMaxSaneEntries) return false;

  for (uint32_t i = 0; i < count; ++i) {
    uint8_t buf[20];
    if (reader.read(buf, 20) != 20) break;

    uint32_t hash = readLe32(buf + 0);
    ImageMeta meta;
    meta.offset = readLe32(buf + 4);
    meta.size = readLe32(buf + 8);
    meta.width = readLe32(buf + 12);
    meta.height = readLe32(buf + 16);
    _entries[hash] = meta;
  }
  return true;
}

bool MediaIndex::lookup(const char* imagePath, ImageMeta& outMeta) const {
  if (!imagePath) return false;
  return lookupHash(fnv1a32(imagePath), outMeta);
}

bool MediaIndex::lookupHash(uint32_t hash, ImageMeta& outMeta) const {
  auto it = _entries.find(hash);
  if (it == _entries.end()) return false;
  outMeta = it->second;
  return true;
}

int MediaIndex::getImageHeight(const char* imagePath) const {
  ImageMeta meta;
  if (lookup(imagePath, meta)) {
    return static_cast<int>(meta.height);
  }
  return static_cast<int>(kDefaultImageHeight);
}

}  // namespace eenk
