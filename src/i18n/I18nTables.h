// eenk — internal helpers shared by the lang_<code>.cpp string tables.
// Not for UI code: use I18n::tr() from I18n.h.
#pragma once

#include "StringIds.h"

#include <array>

namespace I18n {
namespace detail {

struct Entry {
  StrId id;
  const char *text;
};

// One pointer per StrId; nullptr = not translated (falls back to English).
using Table = std::array<const char *, kStrIdCount>;

template <size_t N> constexpr Table buildTable(const Entry (&entries)[N]) {
  Table table{};
  for (size_t i = 0; i < N; ++i)
    table[static_cast<size_t>(entries[i].id)] = entries[i].text;
  return table;
}

template <size_t N> constexpr bool noDuplicates(const Entry (&entries)[N]) {
  for (size_t i = 0; i < N; ++i)
    for (size_t j = i + 1; j < N; ++j)
      if (entries[i].id == entries[j].id)
        return false;
  return true;
}

constexpr bool isComplete(const Table &table) {
  for (const char *s : table)
    if (s == nullptr)
      return false;
  return true;
}

// Defined in lang_<code>.cpp.
const Table &tableEn();
const Table &tableFr();

} // namespace detail
} // namespace I18n
