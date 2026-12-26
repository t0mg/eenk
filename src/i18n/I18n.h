// eenk — UI localization (runtime language selection)
//
// Every user-visible string is identified by a StrId (StringIds.h). All
// language tables are compiled into flash (.rodata); the active one is picked
// at runtime with I18n::setLanguage(), from AppSettings::language at boot and
// from the Language row of the settings screen.
//
//     r->drawText(font, x, y, I18n::tr(StrId::BTN_BACK));
//
// Ids a translation does not provide fall back to English, so new English
// strings never break other languages. Format strings (*_FMT) must keep the
// same printf conversions as English (verified by test_i18n_tables).
//
// Strings are UTF-8. Built-in UI fonts cover Latin-1 + Œ/œ (heading font) and
// much more (body fonts). Use I18n::toUpper() rather than toupper() when
// uppercasing translated text.
#pragma once

#include "StringIds.h"

#include <cstdint>
#include <string>

namespace I18n {

enum class Language : uint8_t {
  EN = 0,
  FR = 1,
  COUNT
};

constexpr size_t kLanguageCount = static_cast<size_t>(Language::COUNT);

/// Selects the active UI language. Out-of-range values select English.
void setLanguage(Language lang);
void setLanguage(uint8_t lang);
Language getLanguage();

/// Text for `id` in the active language (English if not translated).
/// Never returns nullptr.
const char *tr(StrId id);

/// Raw table entry for `id` in `lang`; nullptr if that language does not
/// translate it. Intended for tests and tooling.
const char *translation(Language lang, StrId id);

/// Name of the key, e.g. "BTN_BACK" (tests and tooling).
const char *keyName(StrId id);

/// Language name in that language ("English", "Français"); not translated.
const char *languageName(Language lang);
/// ISO 639-1 code ("en", "fr").
const char *languageCode(Language lang);

/// printf-style formatting into a std::string (no truncation).
std::string format(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/// UTF-8 aware uppercase (ASCII, Latin-1 Supplement and œ). In place.
void toUpper(std::string &s);
void toUpper(char *s);

} // namespace I18n
