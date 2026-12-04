#pragma once

#include <string>

namespace eenk {

enum class TargetHost {
  Eenk,       // extracts .bin, .media, .epdfont
  CrossPlay,  // extracts .bin, .media, .ttf/.otf/.ttc/.cpfont
};

enum class PackageEntryKind {
  Skip,
  StoryBin,
  MediaSidecar,
  EpdFont,
  CrossPlayFont,
};

struct PlannedEntry {
  PackageEntryKind kind = PackageEntryKind::Skip;
  bool shouldExtract = false;
  std::string destFileName;  // basename inside /stories/<folder>/ (e.g. "story.bin")
};

// Sanitize a story title (or fallback stem) into the canonical `/stories/<folder>`
// directory name, matching eenk device-manager.js:
//   lowercase, non-[a-z0-9]+ -> '_', strip leading/trailing '_', cap 32 chars,
//   default to "story".
std::string folderNameFromTitle(const char* title, const char* fallbackStem = nullptr);

// Classify one entry from a .eenk ZIP archive and decide its flat destination
// filename inside `/stories/<folder>/`. Rejects unsafe paths (`..`, absolute,
// directories, hidden dotfiles).
PlannedEntry planPackageEntry(const char* zipEntryPath, TargetHost host);

}  // namespace eenk
