#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "Utf8Nfc.h"

uint32_t utf8NextCodepoint(const unsigned char** string);

inline bool utf8IsCombiningMark(const uint32_t cp) {
  return (cp >= 0x0300 && cp <= 0x036F) ||  // Combining Diacritical Marks
         (cp >= 0x1DC0 && cp <= 0x1DFF) ||  // Supplement
         (cp >= 0x20D0 && cp <= 0x20FF) ||  // For Symbols
         (cp >= 0xFE20 && cp <= 0xFE2F);    // Half Marks
}

/**
 * UTF-8 safe string truncation - removes one character from the end.
 * Returns the new size after removing one UTF-8 character.
 */
size_t utf8RemoveLastChar(std::string& str);

/**
 * UTF-8 safe truncation - removes N characters from the end.
 */
void utf8TruncateChars(std::string& str, size_t numChars);

/**
 * UTF-8 safe strncpy: copies src into dst without splitting multi-byte characters.
 * dstSize is the full buffer size including null terminator.
 * Returns bytes written (excluding null).
 */
size_t utf8SafeCopy(char* dst, size_t dstSize, const char* src);

/**
 * UTF-8 aware in-place uppercase for ASCII, Latin-1 Supplement (à→À … þ→Þ)
 * and œ→Œ. Every mapping keeps the same encoded byte length, so the string is
 * rewritten in place. Other code points (ß, ÿ, non-Latin scripts) are left
 * unchanged. Processes up to len bytes, or up to the NUL terminator if
 * len == SIZE_MAX.
 */
void utf8ToUpperInPlace(char* s, size_t len = SIZE_MAX);
