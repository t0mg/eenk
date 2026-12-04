#include "EenkTags.h"

#include <cstring>

namespace eenk {

namespace {

bool startsWithCaseInsensitive(const char* s, const char* prefix, size_t prefixLen) {
  for (size_t i = 0; i < prefixLen; ++i) {
    if (s[i] == '\0') return false;
    char ca = (s[i] >= 'A' && s[i] <= 'Z') ? static_cast<char>(s[i] + ('a' - 'A')) : s[i];
    char cb = (prefix[i] >= 'A' && prefix[i] <= 'Z') ? static_cast<char>(prefix[i] + ('a' - 'A')) : prefix[i];
    if (ca != cb) return false;
  }
  return true;
}

void rtrimWhitespace(std::string& s) {
  while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) {
    s.pop_back();
  }
}

}  // namespace

bool parseCheckpointTag(const char* rawTag, std::string& outTitle) {
  if (!rawTag) return false;
  while (*rawTag == ' ' || *rawTag == '\t') rawTag++;

  size_t prefixLen = 0;
  if (startsWithCaseInsensitive(rawTag, "CHECKPOINT", 10)) {
    prefixLen = 10;
  } else if (startsWithCaseInsensitive(rawTag, "CHAPTER", 7)) {
    prefixLen = 7;
  }

  if (prefixLen == 0) return false;

  const char* after = rawTag + prefixLen;
  while (*after == ' ' || *after == '\t') after++;
  if (*after == ':') {
    after++;
    while (*after == ' ' || *after == '\t') after++;
  }
  std::string t(after);
  rtrimWhitespace(t);
  outTitle = std::move(t);
  return true;
}

ParsedTag parseTag(const char* rawTag) {
  ParsedTag result;
  if (!rawTag) return result;
  while (*rawTag == ' ' || *rawTag == '\t') rawTag++;

  if (startsWithCaseInsensitive(rawTag, "IMAGE:", 6)) {
    const char* pathStr = rawTag + 6;
    while (*pathStr == ' ' || *pathStr == '\t') pathStr++;
    result.kind = TagKind::Image;
    result.value = pathStr;
    rtrimWhitespace(result.value);
    return result;
  }

  std::string title;
  if (parseCheckpointTag(rawTag, title)) {
    result.kind = TagKind::Checkpoint;
    result.value = std::move(title);
    return result;
  }

  return result;
}

std::string trimWhitespace(const char* raw) {
  if (!raw) return {};
  const char* b = raw;
  while (*b == ' ' || *b == '\t' || *b == '\r' || *b == '\n') ++b;
  const char* e = b + std::strlen(b);
  while (e > b && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) --e;
  return std::string(b, static_cast<size_t>(e - b));
}

}  // namespace eenk
