#include "EenkPackage.h"

#include <cstring>

namespace eenk {

namespace {

bool endsWithCaseInsensitive(const std::string& s, const char* suffix) {
  size_t sufLen = std::strlen(suffix);
  if (s.size() < sufLen) return false;
  size_t off = s.size() - sufLen;
  for (size_t i = 0; i < sufLen; ++i) {
    char ca = s[off + i];
    char cb = suffix[i];
    if (ca >= 'A' && ca <= 'Z') ca = static_cast<char>(ca + ('a' - 'A'));
    if (cb >= 'A' && cb <= 'Z') cb = static_cast<char>(cb + ('a' - 'A'));
    if (ca != cb) return false;
  }
  return true;
}

std::string sanitizeSlug(const char* raw) {
  if (!raw) return {};
  std::string out;
  bool lastUnderscore = true;  // suppresses leading underscores
  for (const char* p = raw; *p != '\0'; ++p) {
    unsigned char c = static_cast<unsigned char>(*p);
    if (c >= 'A' && c <= 'Z') c = static_cast<unsigned char>(c + ('a' - 'A'));
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) {
      out.push_back(static_cast<char>(c));
      lastUnderscore = false;
    } else if (!lastUnderscore) {
      out.push_back('_');
      lastUnderscore = true;
    }
  }
  while (!out.empty() && out.back() == '_') out.pop_back();
  if (out.size() > 32) {
    out.resize(32);
  }
  return out;
}

bool hasUnsafeComponent(const char* path) {
  if (!path || path[0] == '\0') return true;
  if (path[0] == '/' || path[0] == '\\') return true;
  const char* p = path;
  while (*p) {
    const char* segStart = p;
    while (*p && *p != '/' && *p != '\\') ++p;
    size_t len = static_cast<size_t>(p - segStart);
    if (len == 2 && segStart[0] == '.' && segStart[1] == '.') return true;
    if (len == 0 && *p != '\0') return true;  // double slash
    if (*p) ++p;
  }
  return false;
}

}  // namespace

std::string folderNameFromTitle(const char* title, const char* fallbackStem) {
  std::string slug = sanitizeSlug(title);
  if (!slug.empty()) return slug;
  if (fallbackStem) {
    std::string stem(fallbackStem);
    if (endsWithCaseInsensitive(stem, ".eenk")) {
      stem.resize(stem.size() - 5);
    } else if (endsWithCaseInsensitive(stem, ".bin")) {
      stem.resize(stem.size() - 4);
    }
    slug = sanitizeSlug(stem.c_str());
    if (!slug.empty()) return slug;
  }
  return "story";
}

PlannedEntry planPackageEntry(const char* zipEntryPath, TargetHost host) {
  PlannedEntry plan;
  if (hasUnsafeComponent(zipEntryPath)) return plan;

  std::string raw(zipEntryPath);
  if (raw.empty() || raw.back() == '/' || raw.back() == '\\') return plan;

  // Reject macOS resource forks / hidden metadata directories (__MACOSX/...).
  if (raw.rfind("__MACOSX/", 0) == 0 || raw.rfind("__MACOSX\\", 0) == 0) return plan;

  size_t sep = raw.find_last_of("/\\");
  std::string base = (sep == std::string::npos) ? raw : raw.substr(sep + 1);
  if (base.empty() || base[0] == '.') return plan;

  if (endsWithCaseInsensitive(base, ".bin")) {
    plan.kind = PackageEntryKind::StoryBin;
    plan.shouldExtract = true;
    plan.destFileName = "story.bin";
  } else if (endsWithCaseInsensitive(base, ".media")) {
    plan.kind = PackageEntryKind::MediaSidecar;
    plan.shouldExtract = true;
    plan.destFileName = "story.media";
  } else if (endsWithCaseInsensitive(base, ".epdfont")) {
    plan.kind = PackageEntryKind::EpdFont;
    plan.shouldExtract = (host == TargetHost::Eenk);
    plan.destFileName = base;
  } else if (endsWithCaseInsensitive(base, ".ttf") || endsWithCaseInsensitive(base, ".otf") ||
             endsWithCaseInsensitive(base, ".ttc") || endsWithCaseInsensitive(base, ".cpfont")) {
    plan.kind = PackageEntryKind::CrossPlayFont;
    plan.shouldExtract = (host == TargetHost::CrossPlay);
    plan.destFileName = base;
  }

  return plan;
}

}  // namespace eenk
