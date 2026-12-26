#include "I18n.h"
#include "I18nTables.h"

#include <Utf8.h>

#include <cstdarg>
#include <cstdio>
#include <vector>

namespace I18n {

namespace {

const char *const kKeyNames[] = {
#define EENK_I18N_NAME(k) #k,
    EENK_I18N_KEYS(EENK_I18N_NAME)
#undef EENK_I18N_NAME
};
static_assert(sizeof(kKeyNames) / sizeof(kKeyNames[0]) == kStrIdCount,
              "key name table out of sync with StrId");

const detail::Table *tableFor(Language lang) {
  switch (lang) {
  case Language::FR:
    return &detail::tableFr();
  case Language::EN:
  default:
    return &detail::tableEn();
  }
}

Language g_language = Language::EN;
const detail::Table *g_table = nullptr; // nullptr until setLanguage(): English

} // namespace

void setLanguage(Language lang) {
  if (static_cast<size_t>(lang) >= kLanguageCount)
    lang = Language::EN;
  g_language = lang;
  g_table = tableFor(lang);
}

void setLanguage(uint8_t lang) { setLanguage(static_cast<Language>(lang)); }

Language getLanguage() { return g_language; }

const char *tr(StrId id) {
  const size_t i = static_cast<size_t>(id);
  if (i >= kStrIdCount)
    return "";
  if (g_table) {
    const char *s = (*g_table)[i];
    if (s)
      return s;
  }
  return detail::tableEn()[i];
}

const char *translation(Language lang, StrId id) {
  const size_t i = static_cast<size_t>(id);
  if (i >= kStrIdCount || static_cast<size_t>(lang) >= kLanguageCount)
    return nullptr;
  return (*tableFor(lang))[i];
}

const char *keyName(StrId id) {
  const size_t i = static_cast<size_t>(id);
  return i < kStrIdCount ? kKeyNames[i] : "";
}

const char *languageName(Language lang) {
  switch (lang) {
  case Language::FR:
    return "Français";
  case Language::EN:
  default:
    return "English";
  }
}

const char *languageCode(Language lang) {
  switch (lang) {
  case Language::FR:
    return "fr";
  case Language::EN:
  default:
    return "en";
  }
}

std::string format(const char *fmt, ...) {
  if (!fmt)
    return std::string();

  va_list args;
  va_start(args, fmt);
  va_list copy;
  va_copy(copy, args);
  char stackBuf[192];
  const int needed = vsnprintf(stackBuf, sizeof(stackBuf), fmt, args);
  va_end(args);

  std::string out;
  if (needed < 0) {
    va_end(copy);
    return out;
  }
  if (static_cast<size_t>(needed) < sizeof(stackBuf)) {
    out.assign(stackBuf, static_cast<size_t>(needed));
  } else {
    std::vector<char> heapBuf(static_cast<size_t>(needed) + 1);
    vsnprintf(heapBuf.data(), heapBuf.size(), fmt, copy);
    out.assign(heapBuf.data(), static_cast<size_t>(needed));
  }
  va_end(copy);
  return out;
}

void toUpper(std::string &s) {
  if (!s.empty())
    utf8ToUpperInPlace(&s[0], s.size());
}

void toUpper(char *s) {
  if (s)
    utf8ToUpperInPlace(s);
}

} // namespace I18n
