// eenk — Library implementation
// Scrollable story browser: scans /eenk/ on SD, shows title/author/size,
// launches selected story via BootManager.
#include "Library.h"
#include "../i18n/I18n.h"
#include "BatteryWidget.h"
#include "ListItemWidget.h"
#include "LoadingWidget.h"
#include "StoryMetadata.h"
#include "SystemUI.h"
#include "os/BootManager.h"

#include "ImageWidget.h"
#include "NeuStyle.h"
#include "QuickMenuWidget.h"
#ifdef EENK_ENABLE_ZCODE
#include <eenk/EenkZBlorb.h>
#endif
#include <GfxRenderer.h>
#include <SDCardManager.h>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#if defined(PLATFORM_ESP32) || defined(PLATFORM_NATIVE)
#ifdef PLATFORM_ESP32
#include "HalInit.h"
#include "HalTypes.h"
#include <Arduino.h>
#include <InputManager.h>
#include <SPI.h>
#include <esp_heap_caps.h>
#include <esp_sleep.h>

#else
#include <dirent.h>
#include <sys/stat.h>
#endif
#else
// ── Native / SDL simulation ────────────────────────────────────────────────
#include <dirent.h>
#include <sys/stat.h>
#endif

// ─────────────────────────────────────────────────────────────────────────────

Library::Library(IDisplay &display, IInput &input, BatteryWidget &battery,
                 IFrontlight *frontlight, AppSettings &settings)
    : _display(display), _input(input), _battery(battery),
      _frontlight(frontlight), _settings(settings) {
  allocateEntries();
}

Library::~Library() {
  free(_entries); // StoryEntry is trivially destructible
  _entries = nullptr;
  _capacity = 0;
}

// ─── allocateEntries()
// ─────────────────────────────────────────────────────────
// The list size adapts to the reader: boards with PSRAM (ESP32-S3: X4 Pro,
// X4 Classic, Sticky) get the full per-target cap in PSRAM; the ESP32-C3
// (X3/X4, no PSRAM) gets as many entries as the internal heap allows while
// keeping EENK_LIBRARY_HEAP_RESERVE free; the desktop build gets the cap.

static Library::StoryEntry *library_alloc_entries(size_t n, bool psram) {
  const size_t bytes = n * sizeof(Library::StoryEntry);
  void *p = nullptr;
#ifdef PLATFORM_ESP32
  p = psram ? heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)
            : heap_caps_malloc(bytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
#else
  (void)psram;
  p = malloc(bytes);
#endif
  return static_cast<Library::StoryEntry *>(p);
}

int Library::allocateEntries() {
  free(_entries);
  _entries = nullptr;
  _capacity = 0;
  const size_t entrySize = sizeof(StoryEntry);
  size_t want = (size_t)MAX_STORIES_CAP;

#ifdef PLATFORM_ESP32
#ifdef BOARD_HAS_PSRAM
  if (psramFound()) {
    _entries = library_alloc_entries(want, true);
    if (_entries) _capacity = (int)want;
  }
#endif
  if (!_entries) {
    const size_t largest =
        heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    const size_t reserve = (size_t)EENK_LIBRARY_HEAP_RESERVE;
    size_t fit = largest > reserve ? (largest - reserve) / entrySize : 0;
    if (fit < want) want = fit;
    if (want < (size_t)MIN_STORIES) want = MIN_STORIES; // try anyway
    while (want > 0 && !_entries) {
      _entries = library_alloc_entries(want, false);
      if (_entries) {
        _capacity = (int)want;
      } else {
        want = want > (size_t)MIN_STORIES ? want - want / 4 : want / 2;
      }
    }
  }
  Serial.printf("[Library] story list: %d entries (%u bytes each, cap %d, "
                "largest free block %u)\n",
                _capacity, (unsigned)entrySize, MAX_STORIES_CAP,
                (unsigned)heap_caps_get_largest_free_block(
                    MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT));
#else
  _entries = library_alloc_entries(want, false);
  if (_entries) _capacity = (int)want;
#endif

  for (int i = 0; i < _capacity; i++) {
    new (&_entries[i]) StoryEntry();
  }
  return _capacity;
}

void Library::clearEntries() {
  for (int i = 0; i < _capacity; i++) {
    _entries[i] = StoryEntry();
  }
}

static uint32_t library_fnv1a_32(const char *str) {
  uint32_t hash = 2166136261u;
  while (*str) {
    hash ^= (unsigned char)*str++;
    hash *= 16777619u;
  }
  return hash;
}

void Library::parseThumbMetadata(Library::StoryEntry &e) {
  e.thumbPath[0] = '\0';
  e.thumbOffset = 0;
  e.thumbSize = 0;
  e.thumbW = 0;
  e.thumbH = 0;

  char mediaPath[256];
  snprintf(mediaPath, sizeof(mediaPath), "%s", e.path);
  char *dot = strrchr(mediaPath, '.');
  if (dot) {
    strcpy(dot, ".media");
  } else {
    return;
  }

  auto file = SDCardManager::getInstance().openFile(mediaPath);
  if (!file)
    return;

  uint32_t magic = 0;
  if (file.read((uint8_t *)&magic, 4) != 4 || magic != 0x4D4B4E45) { // "ENKM"
    file.close();
    return;
  }

  uint32_t numEntries = 0;
  if (file.read((uint8_t *)&numEntries, 4) != 4) {
    file.close();
    return;
  }

  uint32_t targetHash = library_fnv1a_32("@thumbnail");

  for (uint32_t i = 0; i < numEntries; ++i) {
    uint32_t hash = 0, offset = 0, size = 0, w = 0, h = 0;
    if (file.read((uint8_t *)&hash, 4) != 4)
      break;
    if (file.read((uint8_t *)&offset, 4) != 4)
      break;
    if (file.read((uint8_t *)&size, 4) != 4)
      break;
    if (file.read((uint8_t *)&w, 4) != 4)
      break;
    if (file.read((uint8_t *)&h, 4) != 4)
      break;

    if (hash == targetHash) {
      e.thumbOffset = offset;
      e.thumbSize = size;
      e.thumbW = (uint16_t)w;
      e.thumbH = (uint16_t)h;
      break;
    }
  }

  file.close();
}

void Library::parseEpubThumbCache(StoryEntry &e) {
  e.thumbPath[0] = '\0';

  const char *lastSlash = strrchr(e.path, '/');
#ifdef _WIN32
  const char *lastBackslash = strrchr(e.path, '\\');
  if (lastBackslash > lastSlash)
    lastSlash = lastBackslash;
#endif
  const char *filename = lastSlash ? lastSlash + 1 : e.path;

  char stem[128] = {};
  strncpy(stem, filename, sizeof(stem) - 1);
  char *dot = strrchr(stem, '.');
  if (dot)
    *dot = '\0';

#ifdef PLATFORM_ESP32
  const char *prefix = "/.eenk_cache/";
#else
  const char *prefix = ".eenk_cache/";
#endif

  char thumbPath[256];
  snprintf(thumbPath, sizeof(thumbPath), "%s%s/thumb.bin", prefix, stem);

  auto file = SDCardManager::getInstance().openFile(thumbPath);
  if (!file)
    return;

  uint16_t width = 0, height = 0;
  uint32_t reserved = 0;
  if (file.read((uint8_t *)&width, 2) != 2 ||
      file.read((uint8_t *)&height, 2) != 2 ||
      file.read((uint8_t *)&reserved, 4) != 4) {
    file.close();
    return;
  }
  file.close();

  e.thumbW = width;
  e.thumbH = height;
  e.thumbOffset = 8;
  e.thumbSize = ((width + 7) / 8) * height;
  strncpy(e.thumbPath, thumbPath, sizeof(e.thumbPath) - 1);
  e.thumbPath[sizeof(e.thumbPath) - 1] = '\0';
}

// ─── titleFromFilename()
// ──────────────────────────────────────────────────────

void Library::titleFromFilename(const char *filename, char *outTitle,
                                size_t outLen) {
  if (outLen == 0)
    return;

  // Copy filename, stripping ".bin" suffix (case-insensitive).
  size_t len = strlen(filename);
  if (len > 4) {
    const char *ext = filename + len - 4;
    if (ext[0] == '.' && (ext[1] == 'b' || ext[1] == 'B') &&
        (ext[2] == 'i' || ext[2] == 'I') && (ext[3] == 'n' || ext[3] == 'N')) {
      len -= 4;
    }
  }
  size_t copyLen = (len < outLen - 1) ? len : outLen - 1;
  strncpy(outTitle, filename, copyLen);
  outTitle[copyLen] = '\0';

  // Replace '_' and '-' with spaces; capitalise first letter.
  for (size_t i = 0; i < copyLen; i++) {
    if (outTitle[i] == '_' || outTitle[i] == '-') {
      outTitle[i] = ' ';
    }
  }
  if (copyLen > 0) {
    outTitle[0] = (char)toupper((unsigned char)outTitle[0]);
  }
}

// ─── titleFromPath()
// ──────────────────────────────────────────────────────────────

void Library::titleFromPath(const char *storyPath, char *outTitle,
                            size_t outLen) {
  if (outLen == 0 || !storyPath || !storyPath[0])
    return;

  const char *lastSlash = strrchr(storyPath, '/');
#ifdef _WIN32
  const char *lastBackslash = strrchr(storyPath, '\\');
  if (lastBackslash > lastSlash)
    lastSlash = lastBackslash;
#endif

  const char *filename = lastSlash ? lastSlash + 1 : storyPath;

  // Extract stem name
  char stem[128] = {};
  strncpy(stem, filename, sizeof(stem) - 1);
  char *dot = strrchr(stem, '.');
  if (dot)
    *dot = '\0';

  // Check if stem is generic (main, index, story)
  bool isGeneric =
      (strcasecmp(stem, "main") == 0 || strcasecmp(stem, "index") == 0 ||
       strcasecmp(stem, "story") == 0);

  if (isGeneric && lastSlash && lastSlash > storyPath) {
    const char *prevSlash = lastSlash - 1;
    while (prevSlash > storyPath && *prevSlash != '/' && *prevSlash != '\\') {
      prevSlash--;
    }
    const char *parentStart =
        (*prevSlash == '/' || *prevSlash == '\\') ? prevSlash + 1 : prevSlash;
    size_t parentLen = lastSlash - parentStart;
    if (parentLen > 0 && parentLen < outLen) {
      strncpy(outTitle, parentStart, parentLen);
      outTitle[parentLen] = '\0';

      for (size_t i = 0; i < parentLen; i++) {
        if (outTitle[i] == '_' || outTitle[i] == '-')
          outTitle[i] = ' ';
      }
      outTitle[0] = (char)toupper((unsigned char)outTitle[0]);
      return;
    }
  }

  titleFromFilename(filename, outTitle, outLen);
}

// ─── formatSize()
// ─────────────────────────────────────────────────────────────

void Library::formatSize(uint32_t bytes, char *out, size_t outLen) {
  if (bytes >= 1024u * 1024u) {
    // Show as X.X MB
    uint32_t mb10 = (bytes * 10u) / (1024u * 1024u);
    if (mb10 % 10 == 0) {
      snprintf(out, outLen, I18n::tr(StrId::SIZE_MB_INT_FMT), (unsigned int)(mb10 / 10));
    } else {
      snprintf(out, outLen, I18n::tr(StrId::SIZE_MB_DEC_FMT), (unsigned int)(mb10 / 10),
               (unsigned int)(mb10 % 10));
    }
  } else {
    snprintf(out, outLen, I18n::tr(StrId::SIZE_KB_FMT), (unsigned int)((bytes + 512u) / 1024u));
  }
}

// ─── focusLoadedStory() ──────────────────────────────────────────────────────

void Library::focusLoadedStory() {
  for (int i = 0; i < _numEntries; i++) {
    if (_entries[i].isCurrentlyLoaded) {
      _selectedIndex = i;
      clampScroll();
      break;
    }
  }
}

// ─── sortEntries()
// ────────────────────────────────────────────────────────────

static int library_compare_titles(const void *a, const void *b) {
  return strcasecmp(static_cast<const Library::StoryEntry *>(a)->title,
                    static_cast<const Library::StoryEntry *>(b)->title);
}

void Library::sortEntries() {
  // qsort: the list can hold hundreds of entries on PSRAM boards.
  if (_entries && _numEntries > 1) {
    qsort(_entries, (size_t)_numEntries, sizeof(StoryEntry),
          library_compare_titles);
  }
}

// ─── scanSD()
// ─────────────────────────────────────────────────────────────────

#ifdef EENK_ENABLE_ZCODE
static bool probeZCodeFileForLibrary(const char *path, Library::StoryEntry &e) {
  eenk::ZStoryProbe probe{};
#ifdef PLATFORM_ESP32
  File zf = SD_FS.open(path, FILE_READ);
  if (!zf) return false;
  const size_t fsize = zf.size();
  auto readAt = +[](void *user, size_t offset, uint8_t *dst, size_t len) -> size_t {
    File *fp = static_cast<File *>(user);
    if (!fp->seek(offset)) return 0;
    return fp->read(dst, len);
  };
  bool ok = eenk::probeZStoryMetadata(readAt, &zf, fsize, probe);
  zf.close();
  if (!ok) return false;
#else
  FILE *fp = fopen(path, "rb");
  if (!fp) return false;
  fseek(fp, 0, SEEK_END);
  const long sz = ftell(fp);
  const size_t fsize = sz > 0 ? static_cast<size_t>(sz) : 0;
  auto readAt = +[](void *user, size_t offset, uint8_t *dst, size_t len) -> size_t {
    FILE *f = static_cast<FILE *>(user);
    if (fseek(f, static_cast<long>(offset), SEEK_SET) != 0) return 0;
    return fread(dst, 1, len, f);
  };
  bool ok = eenk::probeZStoryMetadata(readAt, fp, fsize, probe);
  fclose(fp);
  if (!ok) return false;
#endif

  e.hasMetadata = !probe.title.empty();
  if (!probe.title.empty()) {
    strncpy(e.title, probe.title.c_str(), sizeof(e.title) - 1);
    e.title[sizeof(e.title) - 1] = '\0';
  } else {
    // Strip extension & humanize filename stem
    const char *slash = strrchr(path, '/');
    const char *base = slash ? slash + 1 : path;
    char stem[64] = {};
    strncpy(stem, base, sizeof(stem) - 1);
    char *dot = strrchr(stem, '.');
    if (dot) *dot = '\0';
    for (size_t i = 0; stem[i]; ++i) {
      if (stem[i] == '_' || stem[i] == '-') stem[i] = ' ';
    }
    if (stem[0]) stem[0] = (char)toupper((unsigned char)stem[0]);
    strncpy(e.title, stem, sizeof(e.title) - 1);
    e.title[sizeof(e.title) - 1] = '\0';
  }

  if (!probe.author.empty()) {
    strncpy(e.author, probe.author.c_str(), sizeof(e.author) - 1);
    e.author[sizeof(e.author) - 1] = '\0';
  } else if (probe.isBlorb && probe.zVersion > 0) {
    snprintf(e.author, sizeof(e.author), "Z-Blorb (v%u)", (unsigned)probe.zVersion);
  } else if (probe.isBlorb) {
    snprintf(e.author, sizeof(e.author), "Z-Blorb");
  } else {
    snprintf(e.author, sizeof(e.author), "Z-Machine v%u", (unsigned)probe.zVersion);
  }
  return true;
}
#endif

void Library::scanSD() {
  _numEntries = 0;
  _listTruncated = false;
  clearEntries();

  // Retrieve the currently-loaded story path from NVS so we can mark it.
  char currentPath[128] = {};
  BootManager::getStoryPath(currentPath, sizeof(currentPath));

#ifdef PLATFORM_ESP32
  // ── ESP32: read recursively from SD card ─────────────────────────────────
  auto scanDirRecursive = [&](auto self, const char *dirPath,
                              int depth) -> void {
    if (depth > 2 || _listTruncated)
      return;

    File dir = SD_FS.open(dirPath);
    if (!dir || !dir.isDirectory())
      return;

    yield();
    File f = dir.openNextFile();
    while (f && !_listTruncated) {
      // 3-4 SD operations per file: keep the task watchdog fed on big cards.
      yield();
      String nameStr = f.name();
      const char *rawName = nameStr.c_str();

      const char *lastSlash = strrchr(rawName, '/');
      const char *baseName = lastSlash ? lastSlash + 1 : rawName;

      if (f.isDirectory()) {
        if (baseName[0] != '.' && strcasecmp(baseName, "fonts") != 0 &&
            strcasecmp(baseName, "system") != 0 &&
            strcasecmp(baseName, ".eenk_saves") != 0) {
          char subPath[256];
          if (rawName[0] == '/') {
            snprintf(subPath, sizeof(subPath), "%s", rawName);
          } else {
            snprintf(subPath, sizeof(subPath), "%s/%s", dirPath, baseName);
          }
          self(self, subPath, depth + 1);
        }
      } else {
        bool isBin = nameStr.endsWith(".bin") || nameStr.endsWith(".BIN");
        bool isEpub = nameStr.endsWith(".epub") || nameStr.endsWith(".EPUB");
#ifdef EENK_ENABLE_ZCODE
        bool isZCode = !isBin && !isEpub && eenk::isZStoryFilename(baseName);
#else
        bool isZCode = false;
#endif
        if (isBin || isEpub || isZCode) {
          if (_numEntries >= _capacity) {
            // A story that does not fit: the list really is truncated.
            _listTruncated = true;
            break;
          }
          StoryEntry &e = _entries[_numEntries];

          if (rawName[0] == '/') {
            snprintf(e.path, sizeof(e.path), "%s", rawName);
          } else {
            snprintf(e.path, sizeof(e.path), "%s/%s", dirPath, baseName);
          }
          e.sizeBytes = (uint32_t)f.size();
          if (isEpub) {
            e.contentType = StoryEntry::ContentType::EPUB_BOOK;
          } else if (isZCode) {
            e.contentType = StoryEntry::ContentType::ZCODE_STORY;
          } else {
            e.contentType = StoryEntry::ContentType::INK_STORY;
          }

          if (isBin) {
            StoryMetadata meta;
            if (StoryMetadata::readFromSD(e.path, &meta)) {
              e.hasMetadata = true;
              strncpy(e.title, meta.title, sizeof(e.title) - 1);
              strncpy(e.author, meta.author, sizeof(e.author) - 1);
              e.title[sizeof(e.title) - 1] = '\0';
              e.author[sizeof(e.author) - 1] = '\0';

              if (e.title[0] == '\0') {
                titleFromPath(e.path, e.title, sizeof(e.title));
              }
            } else {
              e.hasMetadata = false;
              titleFromPath(e.path, e.title, sizeof(e.title));
            }
#ifdef EENK_ENABLE_ZCODE
          } else if (isZCode) {
            if (!probeZCodeFileForLibrary(e.path, e)) {
              f = dir.openNextFile();
              continue;
            }
#endif
          } else {
            // EPUB: derive title from filename for now
            // TODO: extract from OPF metadata via Book::open()
            e.hasMetadata = false;
            titleFromPath(e.path, e.title, sizeof(e.title));
            e.author[0] = '\0';
          }

          char savePath[256];
          StoryMetadata::getSavePath(e.path, savePath, sizeof(savePath));
          e.hasSave = SD_FS.exists(savePath);

          e.isCurrentlyLoaded =
              (currentPath[0] != '\0' && strcmp(e.path, currentPath) == 0);

          parseThumbMetadata(e);
          if (isEpub) {
            parseEpubThumbCache(e);
          }

          _numEntries++;
        }
      }
      f = dir.openNextFile();
    }
    dir.close();
  };

  scanDirRecursive(scanDirRecursive, "/stories", 0);
  scanDirRecursive(scanDirRecursive, "/books", 0);

#else
  // ── Native: scan local stories/ directory recursively ────────────────────
  auto scanNativeDirRecursive = [&](auto self, const char *dirPath,
                                    int depth) -> void {
    if (depth > 2 || _listTruncated)
      return;

    DIR *dp = opendir(dirPath);
    if (!dp)
      return;

    struct dirent *ent;
    while ((ent = readdir(dp)) != nullptr && !_listTruncated) {
      const char *name = ent->d_name;
      if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0 || name[0] == '.')
        continue;

      char fullPath[256];
      snprintf(fullPath, sizeof(fullPath), "%s/%s", dirPath, name);

      struct stat st;
      if (stat(fullPath, &st) != 0)
        continue;

      if (S_ISDIR(st.st_mode)) {
        if (strcasecmp(name, "fonts") != 0 && strcasecmp(name, "system") != 0 &&
            strcasecmp(name, ".eenk_saves") != 0) {
          self(self, fullPath, depth + 1);
        }
      } else if (S_ISREG(st.st_mode)) {
        size_t nlen = strlen(name);
        bool isBin = false;
        bool isEpub = false;
        if (nlen >= 4) {
          const char *ext = name + nlen - 4;
          isBin = (ext[0] == '.' && (ext[1] == 'b' || ext[1] == 'B') &&
                   (ext[2] == 'i' || ext[2] == 'I') &&
                   (ext[3] == 'n' || ext[3] == 'N'));
        }
        if (nlen >= 5) {
          const char *ext = name + nlen - 5;
          isEpub = (ext[0] == '.' && (ext[1] == 'e' || ext[1] == 'E') &&
                    (ext[2] == 'p' || ext[2] == 'P') &&
                    (ext[3] == 'u' || ext[3] == 'U') &&
                    (ext[4] == 'b' || ext[4] == 'B'));
        }
#ifdef EENK_ENABLE_ZCODE
        bool isZCode = !isBin && !isEpub && eenk::isZStoryFilename(name);
#else
        bool isZCode = false;
#endif
        if (isBin || isEpub || isZCode) {
          if (_numEntries >= _capacity) {
            // A story that does not fit: the list really is truncated.
            _listTruncated = true;
            break;
          }
          StoryEntry &e = _entries[_numEntries];
          strncpy(e.path, fullPath, sizeof(e.path) - 1);
          e.sizeBytes = (uint32_t)st.st_size;
          e.hasMetadata = false;
          if (isEpub) {
            e.contentType = StoryEntry::ContentType::EPUB_BOOK;
          } else if (isZCode) {
            e.contentType = StoryEntry::ContentType::ZCODE_STORY;
          } else {
            e.contentType = StoryEntry::ContentType::INK_STORY;
          }
#ifdef EENK_ENABLE_ZCODE
          if (isZCode) {
            if (!probeZCodeFileForLibrary(e.path, e)) continue;
          } else
#endif
          {
            titleFromPath(e.path, e.title, sizeof(e.title));
            e.author[0] = '\0';
          }

          char savePath[256];
          StoryMetadata::getSavePath(e.path, savePath, sizeof(savePath));
          e.hasSave = false; // native stub
          e.isCurrentlyLoaded = false;

          parseThumbMetadata(e);
          if (isEpub) {
            parseEpubThumbCache(e);
          }

          _numEntries++;
        }
      }
    }
    closedir(dp);
  };

  scanNativeDirRecursive(scanNativeDirRecursive, "stories", 0);
  scanNativeDirRecursive(scanNativeDirRecursive, "books", 0);
#endif

  finishScan();
}

// ─── finishScan()
// ─────────────────────────────────────────────────────────────
void Library::finishScan() {
  // _listTruncated is set by the scan only when a story was found after the
  // list was full (exactly _capacity stories is not "full"). The header then
  // tells the user instead of silently hiding the remaining stories.
#ifdef PLATFORM_ESP32
  if (_listTruncated) {
    Serial.printf("[Library] list full: %d stories shown, others skipped\n",
                  _numEntries);
  }
#endif

  sortEntries();
  focusLoadedStory();
}

// ─── clampScroll()
// ────────────────────────────────────────────────────────────

void Library::clampScroll() {
  // Ensure selected is within [0, _numEntries).
  if (_selectedIndex < 0)
    _selectedIndex = 0;
  if (_selectedIndex >= _numEntries)
    _selectedIndex = _numEntries > 0 ? _numEntries - 1 : 0;

  // Scroll up if selected is above the visible window.
  if (_selectedIndex < _scrollOffset) {
    _scrollOffset = _selectedIndex;
  }
  // Scroll down if selected is below the visible window.
  if (_selectedIndex >= _scrollOffset + VISIBLE_ITEMS) {
    _scrollOffset = _selectedIndex - VISIBLE_ITEMS + 1;
  }
  // Keep scrollOffset non-negative.
  if (_scrollOffset < 0)
    _scrollOffset = 0;
}

// ─── renderEntry()
// ────────────────────────────────────────────────────────────

void Library::renderEntry(int index, int yPos, bool selected) {
  auto *r = _display.getRenderer();
  if (!r)
    return;

#if defined(PLATFORM_ESP32) || defined(PLATFORM_NATIVE) ||                     \
    defined(PIO_UNIT_TESTING)
  const StoryEntry &e = _entries[index];

  int cardX = CARD_MARGIN_LEFT;
  int cardY = yPos + 4;
  int cardW = _display.getWidth() - CARD_MARGIN_LEFT - RIGHT_GUTTER_W;
  int cardH = ITEM_H - 8;

  ListItemWidget::draw(
      r, cardX, cardY, cardW, cardH, selected,
      [&](int inX, int inY, int inW, int inH) {
        bool ink = true; // Always black text on white background inside card

        // ── Layout
        int squareW = e.thumbSize > 0 ? inH : 0;
        int textStartX = inX + squareW + 16;
        int annotX = inX + inW - 8;

        // ── Left Side Square (Thumbnail)
        if (e.thumbSize > 0) {
          r->fillRect(inX, inY, squareW, inH, true);
          const char *thumbFile = e.thumbPath[0] ? e.thumbPath : nullptr;
          char mediaPath[256];
          if (!thumbFile) {
            snprintf(mediaPath, sizeof(mediaPath), "%s", e.path);
            char *dot = strrchr(mediaPath, '.');
            if (dot)
              strcpy(dot, ".media");
            thumbFile = mediaPath;
          }

          auto file = SDCardManager::getInstance().openFile(thumbFile);
          if (file) {
            ImageWidget::draw(*r, file, e.thumbOffset, e.thumbSize, e.thumbW,
                              e.thumbH, inX + (squareW - e.thumbW) / 2,
                              inY + (inH - e.thumbH) / 2, e.thumbW, e.thumbH);
            file.close();
          }
        }

        // ── Title & Author Layout
        int lineH_bold = r->getLineHeight(FONT_BOLD);
        int lineH_small = r->getLineHeight(FONT_SMALL);
        bool hasAuthor = (e.author[0] != '\0');

        // Available width for the title
        int maxTitleW = annotX - textStartX;

        int maxTitleLines = e.thumbSize > 0 ? 3 : 2;

        auto titleLinesCheck = r->wrapTextWithHyphenation(
            FONT_BOLD, e.title, maxTitleW, maxTitleLines + 1);
        if (titleLinesCheck.empty()) {
          titleLinesCheck.push_back(e.title);
        }
        int titleLinesCount =
            std::min((int)titleLinesCheck.size(), maxTitleLines);

        int textBlockH = lineH_bold * titleLinesCount;
        if (hasAuthor)
          textBlockH += 2 + lineH_small;
        textBlockH += 8 + 16; // Padding + status line

        int textY = inY + (inH - textBlockH) / 2;
        int currentY = textY;

        for (int i = 0; i < titleLinesCount; ++i) {
          if (i == titleLinesCount - 1 &&
              titleLinesCheck.size() > (size_t)titleLinesCount) {
            std::string remainder = titleLinesCheck[i];
            for (size_t j = i + 1; j < titleLinesCheck.size(); ++j) {
              remainder += " " + titleLinesCheck[j];
            }
            std::string truncTitle =
                r->truncatedText(FONT_BOLD, remainder.c_str(), maxTitleW);
            r->drawText(FONT_BOLD, textStartX, currentY, truncTitle.c_str(),
                        ink);
          } else {
            r->drawText(FONT_BOLD, textStartX, currentY,
                        titleLinesCheck[i].c_str(), ink);
          }
          currentY += lineH_bold;
        }

        if (hasAuthor) {
          int authorY = currentY + 2;
          std::string truncAuthor =
              r->truncatedText(FONT_SMALL, e.author, maxTitleW);
          r->drawText(FONT_SMALL, textStartX, authorY, truncAuthor.c_str(),
                      ink);
          currentY = authorY + lineH_small;
        }

        // ── Status Line (Save icon, Size, Loaded)
        int statusY = currentY + 8;

        int currentX = textStartX;

        // Save indicator: 16x16 floppy icon if hasSave.
        if (e.hasSave) {
          static const uint8_t kFloppyIcon16[32] = {
              0xf0, 0x6c, 0xf0, 0x6e, 0xf0, 0x6f, 0xf0, 0x6f, 0xf0, 0x0f, 0xff,
              0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xc0, 0x03, 0xd9, 0x2b,
              0xd2, 0xab, 0xcb, 0xab, 0xda, 0x93, 0xc0, 0x03, 0xff, 0xff};
          for (int fy = 0; fy < 16; fy++) {
            for (int fx_byte = 0; fx_byte < 2; fx_byte++) {
              uint8_t b = kFloppyIcon16[fy * 2 + fx_byte];
              for (int fx_bit = 0; fx_bit < 8; fx_bit++) {
                if (b & (1 << (7 - fx_bit))) {
                  r->drawPixel(currentX + fx_byte * 8 + fx_bit, statusY + fy,
                               ink);
                }
              }
            }
          }
          currentX += 16 + 8; // width + margin
        }

        // Build size string.
        char sizeStr[16];
        formatSize(e.sizeBytes, sizeStr, sizeof(sizeStr));
        int sizeW = r->getTextWidth(FONT_SMALL, sizeStr);
        int textOffsetY = (16 - lineH_small) / 2;

        r->drawText(FONT_SMALL, currentX, statusY + textOffsetY, sizeStr, ink);
        currentX += sizeW + 12;

        // EPUB type badge.
        if (e.contentType == StoryEntry::ContentType::EPUB_BOOK) {
          r->drawText(FONT_SMALL, currentX, statusY + textOffsetY, "[EPUB]",
                      ink);
          currentX += r->getTextWidth(FONT_SMALL, "[EPUB]") + 12;
        }

        // Currently-loaded marker.
        if (e.isCurrentlyLoaded) {
          r->drawText(FONT_SMALL, currentX, statusY + textOffsetY, I18n::tr(StrId::LIB_BADGE_LOADED),
                      ink);
        }
      });
#else
  // Native: just print something to stdout for debugging.
  (void)index;
  (void)yPos;
  (void)selected;
#endif
}

// ─── renderEmpty()
// ────────────────────────────────────────────────────────────

void Library::renderEmpty() {
  auto *r = _display.getRenderer();
  if (!r)
    return;

#if defined(PLATFORM_ESP32) || defined(PLATFORM_NATIVE) ||                     \
    defined(PIO_UNIT_TESTING)
  const char *line1 = I18n::tr(StrId::LIB_EMPTY_1);
  const char *line2 = I18n::tr(StrId::LIB_EMPTY_2);
  const char *line3 = I18n::tr(StrId::LIB_EMPTY_3);

#ifdef PLATFORM_ESP32
  if (!StorageType::isMounted()) {
    line1 = I18n::tr(StrId::LIB_NO_SD_1);
    line2 = I18n::tr(StrId::LIB_NO_SD_2);
    line3 = I18n::tr(StrId::LIB_NO_SD_3);
  }
#endif

  int lineH = r->getLineHeight(FONT_NORMAL);
  int totalH = lineH * 3 + 8;
  // Centre within the content area (between status bar and hint bar).
  int contentH =
      _display.getHeight() - HeaderWidget::HEIGHT - FooterWidget::HEIGHT;
  int startY = HeaderWidget::HEIGHT + (contentH - totalH) / 2;

  r->drawCenteredText(FONT_BOLD, startY, line1, true);
  r->drawCenteredText(FONT_NORMAL, startY + lineH + 4, line2, true);
  r->drawCenteredText(FONT_NORMAL, startY + lineH * 2 + 8, line3, true);
#endif
}

// ─── renderFooter()
// ──────────────────────────────────────────────────────────────────────────────

void Library::renderFooter() {
  auto *r = _display.getRenderer();
  if (!r)
    return;

  FooterWidget footer;
  footer.btnBack = {true, I18n::tr(StrId::BTN_OPTIONS), I18n::tr(StrId::BTN_BACK), false};
  footer.btnConfirm = {true, I18n::tr(StrId::BTN_OPEN), I18n::tr(StrId::BTN_CONFIRM), true}; // Pill
  footer.btnPrev = {true, I18n::tr(StrId::BTN_PREV), I18n::tr(StrId::BTN_PREV), false};
  footer.btnNext = {true, I18n::tr(StrId::BTN_NEXT), I18n::tr(StrId::BTN_NEXT), false};

  footer.render(r, _display.getWidth(), _display.getHeight());
}

// ─── render()
// ─────────────────────────────────────────────────────────────────

void Library::render() {
  auto *r = _display.getRenderer();
  if (!r) {
    // Text-mode fallback: print list to stdout.
    printf("=== eenk Library ===\n");
    for (int i = 0; i < _numEntries; i++) {
      printf("%s %s\n", (i == _selectedIndex) ? ">" : " ", _entries[i].title);
    }
    return;
  }

  _display.clear();
  HeaderWidget header(_display, _battery);
  char headerTitle[64]; // room for UTF-8 translations
  const char *title = nullptr;
  if (_listTruncated) {
    snprintf(headerTitle, sizeof(headerTitle), I18n::tr(StrId::LIB_FULL_FMT),
             _numEntries);
    title = headerTitle;
  }
  header.render(title, NeuStyle::FONT_HEADING);

  if (_numEntries == 0) {
    renderEmpty();
  } else {
    // Render visible entries.
    int lastVisible = _scrollOffset + VISIBLE_ITEMS;
    if (lastVisible > _numEntries)
      lastVisible = _numEntries;

    for (int i = _scrollOffset; i < lastVisible; i++) {
      int row = i - _scrollOffset;
      int yPos = LIST_TOP_Y + row * ITEM_H;
      renderEntry(i, yPos, i == _selectedIndex);
    }

    int dispW = _display.getWidth();
    int dispH = _display.getHeight();
    int iconSize = 16;
    int arrowX = dispW - RIGHT_GUTTER_W + (RIGHT_GUTTER_W - iconSize) / 2;

    // Scroll arrows in the right gutter (top-right and bottom-right corners).
    if (_scrollOffset > 0) {
      int arrowY = HeaderWidget::HEIGHT + 18;
      r->drawUpTriangleIcon(arrowX, arrowY, iconSize, true);
    }
    if (_scrollOffset + VISIBLE_ITEMS < _numEntries) {
      int arrowY = (dispH - FooterWidget::HEIGHT) - 18 - (iconSize + 1) / 2;
      r->drawDownTriangleIcon(arrowX, arrowY, iconSize, true);
    }
  }

  // First render: do a full (ghosting-clearing) refresh; subsequent renders
  // use a fast partial refresh to minimise flicker.
  renderFooter();

  if (_firstRender) {
#ifdef PLATFORM_ESP32
    // Feed the task watchdog — fullRefresh() blocks for ~2 s.
    yield();
#endif
    if (_needsFullRefresh) {
      _display.fullRefresh();
    } else {
      _display.present();
    }
    _firstRender = false;
  } else {
    _display.present();
  }
}

// ─── launchStory()
// ────────────────────────────────────────────────────────────

void Library::launchStory(int index) {
  if (index < 0 || index >= _numEntries)
    return;

  const StoryEntry &e = _entries[index];

#ifdef PLATFORM_ESP32
  Serial.printf("[Library] Launching: %s\n", e.path);

  // Provide a visual cue that we registered the click before the ESP restarts
  bool isEpub = e.contentType == StoryEntry::ContentType::EPUB_BOOK;
  const char *titleStr =
      isEpub ? (e.isCurrentlyLoaded ? I18n::tr(StrId::LIB_RESUMING_BOOK) : I18n::tr(StrId::LIB_OPENING_BOOK))
             : (e.isCurrentlyLoaded ? I18n::tr(StrId::LIB_RESUMING_STORY) : I18n::tr(StrId::LIB_LOADING_STORY));
  LoadingWidget::show(_display, titleStr, 1.0f);

  // Release SPI peripherals so the next boot can re-initialise them cleanly.
  SD_FS.end();
  SPI.end();
#endif
  if (e.contentType == StoryEntry::ContentType::EPUB_BOOK) {
    BootManager::setBootMode(BootMode::BOOK_READER);
  } else {
    BootManager::setBootMode(BootMode::INK_RUNTIME);
  }
  BootManager::setStoryPath(e.path);
  BootManager::reboot();
  // reboot() never returns on ESP32 (ESP.restart()).
  // On native it calls exit(0).
}

// ─── run()
// ────────────────────────────────────────────────────────────────────

bool Library::run() {
  scanSD();
  focusLoadedStory();
  render();

  while (true) {
    if (_backgroundTask && _backgroundTask()) {
      scanSD();
      focusLoadedStory();
      render();
    }

    SystemUI::checkBatteryAndShutdown(_battery, _display);

    if (_battery.hasStateChanged()) {
      render();
    }

    ButtonEvent ev = _input.pollInput();

    int touchX = -1, touchY = -1;
    if (_input.getTouchPosition(touchX, touchY) && touchX >= 0 && touchY >= 0) {
      _input.resetActivityTimer();
      int dispW = _display.getWidth();
      int dispH = _display.getHeight();

      FooterWidget footer;
      footer.btnBack = {true, I18n::tr(StrId::BTN_OPTIONS), I18n::tr(StrId::BTN_BACK), false};
      footer.btnConfirm = {true, I18n::tr(StrId::BTN_OPEN), I18n::tr(StrId::BTN_CONFIRM), true};
      footer.btnPrev = {true, I18n::tr(StrId::BTN_PREV), I18n::tr(StrId::BTN_PREV), false};
      footer.btnNext = {true, I18n::tr(StrId::BTN_NEXT), I18n::tr(StrId::BTN_NEXT), false};

      ButtonEvent touchEv =
          footer.getButtonEventAt(touchX, touchY, dispW, dispH);
      if (touchEv == ButtonEvent::BACK) {
        return true; // Open settings
      } else if (touchEv == ButtonEvent::CONFIRM) {
        if (_numEntries > 0) {
          launchStory(_selectedIndex);
        }
      } else if (touchEv == ButtonEvent::LEFT) {
        ev = ButtonEvent::LEFT;
      } else if (touchEv == ButtonEvent::RIGHT) {
        ev = ButtonEvent::RIGHT;
      } else {
        int listTop = LIST_TOP_Y;
        int listItemsHeight = VISIBLE_ITEMS * ITEM_H;
        int listBottom = listTop + listItemsHeight;
        int contentH = (dispH - FooterWidget::HEIGHT) - HeaderWidget::HEIGHT;

        if (touchX >= dispW - RIGHT_GUTTER_W) {
          // Touch in right gutter
          if (_scrollOffset > 0 &&
              touchY < HeaderWidget::HEIGHT + contentH / 2) {
            // Tap top-right -> scroll up
            _selectedIndex = std::max(0, _selectedIndex - VISIBLE_ITEMS);
            clampScroll();
            render();
          } else if (_scrollOffset + VISIBLE_ITEMS < _numEntries &&
                     touchY >= HeaderWidget::HEIGHT + contentH / 2 &&
                     touchY < dispH - FooterWidget::HEIGHT) {
            // Tap bottom-right -> scroll down
            _selectedIndex =
                std::min(_numEntries - 1, _selectedIndex + VISIBLE_ITEMS);
            clampScroll();
            render();
          }
        } else if (touchY >= listTop && touchY < listBottom &&
                   _numEntries > 0) {
          int row = (touchY - listTop) / ITEM_H;
          int clickedIdx = _scrollOffset + row;
          if (clickedIdx >= 0 && clickedIdx < _numEntries &&
              clickedIdx < _scrollOffset + VISIBLE_ITEMS) {
            if (_selectedIndex == clickedIdx) {
              launchStory(clickedIdx);
            } else {
              _selectedIndex = clickedIdx;
              render();
            }
          }
        }
      }
    }

    if (ev != ButtonEvent::NONE) {
      _input.resetActivityTimer();
    }

    if (ev == ButtonEvent::SWIPE_UP) {
      ev = ButtonEvent::DOWN;
    } else if (ev == ButtonEvent::SWIPE_DOWN) {
      ev = ButtonEvent::UP;
    }

    if (ev == ButtonEvent::TOP_EDGE_SWIPE) {
      QuickMenuWidget qm(_display, _input, _battery, _frontlight, _settings);
      QuickMenuAction act = qm.show();
      if (act == QuickMenuAction::SLEEP_DEVICE) {
        ev = ButtonEvent::SLEEP;
      } else if (act == QuickMenuAction::OPEN_SETTINGS) {
        return true;
      } else {
        render();
        continue;
      }
    }

    switch (ev) {
    case ButtonEvent::UP:
    case ButtonEvent::LEFT:
      if (_numEntries > 0) {
        _selectedIndex--;
        if (_selectedIndex < 0)
          _selectedIndex = _numEntries - 1;
        clampScroll();
        render();
      }
      break;

    case ButtonEvent::DOWN:
    case ButtonEvent::RIGHT:
      if (_numEntries > 0) {
        _selectedIndex++;
        if (_selectedIndex >= _numEntries)
          _selectedIndex = 0;
        clampScroll();
        render();
      }
      break;

    case ButtonEvent::CONFIRM:
      if (_numEntries > 0) {
        launchStory(_selectedIndex);
        // launchStory reboots or exits; we never get here on ESP32.
      }
      break;

    case ButtonEvent::BACK:
    case ButtonEvent::QUIT:
      // Navigate to Settings.
      return true;

    case ButtonEvent::SLEEP:
#ifdef PLATFORM_ESP32
      // Power off cleanly: no save needed from the library screen.
      {
        SystemUI ui(_display);
        ui.showSleepCover();
      }
      delay(500);
      HalInit::prepareForSleep();
      esp_deep_sleep_start();
      // Never returns.
#endif
      break;

    default:
      // ButtonEvent::NONE and anything else — yield.
#ifdef PLATFORM_ESP32
      delay(10);
#endif
      break;
    }
  }
}
