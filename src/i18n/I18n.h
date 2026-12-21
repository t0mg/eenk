// eenk — UI string tables (compile-time language selection)
//
// The language is chosen at build time by scripts/build_lang.py, which defines
// EENK_LANG_<CODE> from the EENK_LANG environment variable or the custom_lang
// option in platformio.ini:
//
//     EENK_LANG=fr pio run -e x4c
//
// Every language file (lang_<code>.h) must define the same set of Str:: keys
// as lang_en.h; a missing key is a compile error for that language only, so
// build each language after adding keys. Format strings (*_FMT) must keep the
// same printf conversions, in the same order, as the English reference.
//
// Strings are UTF-8. Built-in UI fonts cover Latin-1 + Œ/œ (heading font) and
// much more (body fonts). Use I18n::toUpper() rather than toupper() when
// uppercasing translated text.
#pragma once

#include <string>

#if defined(EENK_LANG_FR)
#include "lang_fr.h"
#else
#include "lang_en.h"
#endif

#ifndef EENK_LANG_CODE
#define EENK_LANG_CODE "en"
#endif

namespace I18n {

/// printf-style formatting into a std::string (no truncation).
std::string format(const char *fmt, ...) __attribute__((format(printf, 1, 2)));

/// UTF-8 aware uppercase (ASCII, Latin-1 Supplement and œ). In place.
void toUpper(std::string &s);
void toUpper(char *s);

} // namespace I18n
