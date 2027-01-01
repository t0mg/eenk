// eenk — ContentFiles implementation
#include "ContentFiles.h"
#include "ui/StoryMetadata.h"

#include <eenk/EenkMeta.h>

#include <cstdio>
#include <cstring>
#include <string>

#ifdef PLATFORM_ESP32
#include "HalTypes.h"
#include <Arduino.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

namespace {

// Save and cache folders live at the root of the SD card on ESP32 and in the
// working directory on native, matching BookEngine / InkEngine.
#ifdef PLATFORM_ESP32
constexpr const char *kRoot = "/";
#else
constexpr const char *kRoot = "";
#endif

// Drops the leading '/' of an SD-absolute path on native.
const char *localPath(const char *path) {
#ifdef PLATFORM_ESP32
  return path;
#else
  return (path[0] == '/') ? path + 1 : path;
#endif
}

void bookStem(const char *path, char *out, size_t outLen) {
  const char *slash = strrchr(path, '/');
  const char *base = slash ? slash + 1 : path;
  const char *dot = strrchr(base, '.');
  size_t len = dot ? static_cast<size_t>(dot - base) : strlen(base);
  if (len >= outLen)
    len = outLen - 1;
  memcpy(out, base, len);
  out[len] = '\0';
}

// ── Storage backends ────────────────────────────────────────────────────────

#ifdef PLATFORM_ESP32

bool fileExists(const char *path) { return SD_FS.exists(path); }

bool removeFile(const char *path) {
  return !SD_FS.exists(path) || SD_FS.remove(path);
}

bool removeDirRecursive(const char *path, int depth = 0) {
  if (depth > 4)
    return false;
  File dir = SD_FS.open(path);
  if (!dir || !dir.isDirectory())
    return !SD_FS.exists(path);
  bool ok = true;
  while (true) {
    File entry = dir.openNextFile();
    if (!entry)
      break;
    // Depending on the SD library version, name() is a full path or a basename.
    char full[256];
    const char *name = entry.name();
    if (name[0] == '/')
      snprintf(full, sizeof(full), "%s", name);
    else
      snprintf(full, sizeof(full), "%s/%s", path, name);
    const bool isDir = entry.isDirectory();
    entry.close();
    yield(); // big caches: keep the task watchdog fed
    if (!(isDir ? removeDirRecursive(full, depth + 1) : SD_FS.remove(full)))
      ok = false;
  }
  dir.close();
  return ok && SD_FS.rmdir(path);
}

#else

bool fileExists(const char *path) {
  struct stat st;
  return stat(path, &st) == 0;
}

bool removeFile(const char *path) {
  return !fileExists(path) || std::remove(path) == 0;
}

bool removeDirRecursive(const char *path, int depth = 0) {
  if (depth > 4)
    return false;
  DIR *dp = opendir(path);
  if (!dp)
    return !fileExists(path);
  bool ok = true;
  struct dirent *ent;
  while ((ent = readdir(dp)) != nullptr) {
    if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0)
      continue;
    char full[256];
    snprintf(full, sizeof(full), "%s/%s", path, ent->d_name);
    struct stat st;
    if (stat(full, &st) != 0)
      continue;
    if (!(S_ISDIR(st.st_mode) ? removeDirRecursive(full, depth + 1)
                              : std::remove(full) == 0))
      ok = false;
  }
  closedir(dp);
  return ok && rmdir(path) == 0;
}

#endif

} // namespace

namespace ContentFiles {

DerivedPaths derivedPaths(const char *path, bool isEpub) {
  DerivedPaths d;
  if (!path || !path[0])
    return d;

  if (isEpub) {
    // Same naming as BookEngine::buildStem() / saveProgress().
    char stem[64];
    bookStem(path, stem, sizeof(stem));
    snprintf(d.save, sizeof(d.save), "%s.eenk_saves/%s.sav", kRoot, stem);
    snprintf(d.cacheDir, sizeof(d.cacheDir), "%s.eenk_cache/%s", kRoot, stem);
  } else {
    char save[160];
    StoryMetadata::getSavePath(path, save, sizeof(save));
    snprintf(d.save, sizeof(d.save), "%s", localPath(save));
    snprintf(d.media, sizeof(d.media), "%s",
             eenk::mediaPathForStory(path).c_str());
  }
  return d;
}

bool removeEntry(const char *path, bool isEpub,
                 const std::function<bool(const char *)> &isShared) {
  if (!path || !path[0])
    return false;

  if (!removeFile(path) || fileExists(path))
    return false;

  // The entry is gone; its derived data is best effort.
  const DerivedPaths d = derivedPaths(path, isEpub);
  auto owned = [&](const char *p) { return p[0] && !(isShared && isShared(p)); };
  if (owned(d.save))
    removeFile(d.save);
  if (owned(d.media))
    removeFile(d.media);
  if (owned(d.cacheDir))
    removeDirRecursive(d.cacheDir);
  return true;
}

} // namespace ContentFiles
