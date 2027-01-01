// eenk — ContentFiles
// Removal of library content (Ink stories and EPUB books) from storage,
// together with the data eenk derived from it. Paths are the ones the
// library scan produces: absolute on the SD card ("/books/x.epub") on ESP32,
// relative to the working directory ("books/x.epub") on native.
#pragma once

#include <cstddef>
#include <functional>

namespace ContentFiles {

// Files and folders removed with a library entry, beside the entry itself.
struct DerivedPaths {
  char save[160] = {};      // save game (stories: StoryMetadata::getSavePath,
                            // books: <saves>/<stem>.sav)
  char media[160] = {};     // stories only: .media sidecar (images, cover)
  char cacheDir[160] = {};  // books only: page / thumbnail / TOC cache folder
};

// Computes the derived paths of a story (.bin) or book (.epub). Never
// includes folders the user created or shared files such as fonts.
DerivedPaths derivedPaths(const char *path, bool isEpub);

// Deletes the entry's file, then its save, sidecar and cache (missing ones
// are ignored). A derived path for which isShared() returns true (another
// library entry uses the same save or cache) is kept. Returns true when the
// entry's file is gone afterwards.
bool removeEntry(const char *path, bool isEpub,
                 const std::function<bool(const char *)> &isShared = nullptr);

} // namespace ContentFiles
