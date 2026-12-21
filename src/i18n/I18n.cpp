#include "I18n.h"

#include <Utf8.h>

#include <cstdarg>
#include <cstdio>
#include <vector>

namespace I18n {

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

void toUpper(std::string &s) { utf8ToUpperInPlace(&s[0], s.size()); }

void toUpper(char *s) {
  if (s)
    utf8ToUpperInPlace(s);
}

} // namespace I18n
