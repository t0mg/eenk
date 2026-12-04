#include "InkRichTextParser.h"
#include <eenk/EenkMarkup.h>

static EpdFontFamily::Style toEpdStyle(eenk::TextStyle style) {
  switch (style) {
    case eenk::TextStyle::Bold:       return EpdFontFamily::BOLD;
    case eenk::TextStyle::Italic:     return EpdFontFamily::ITALIC;
    case eenk::TextStyle::BoldItalic: return EpdFontFamily::BOLD_ITALIC;
    default:                          return EpdFontFamily::REGULAR;
  }
}

std::vector<TextRun> InkRichTextParser::parse(const char* text) {
  std::vector<eenk::StyledRun> parsed = eenk::parseMarkup(text);
  std::vector<TextRun> runs;
  runs.reserve(parsed.size());
  for (auto& r : parsed) {
    runs.emplace_back(std::move(r.text), toEpdStyle(r.style));
  }
  return runs;
}
