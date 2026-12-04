#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace eenk {

enum class TextStyle : uint8_t {
  Regular = 0,
  Bold = 1,
  Italic = 2,
  BoldItalic = 3,
};

struct StyledRun {
  std::string text;
  TextStyle style = TextStyle::Regular;

  StyledRun() = default;
  StyledRun(std::string t, TextStyle s = TextStyle::Regular) : text(std::move(t)), style(s) {}

  bool operator==(const StyledRun& o) const { return style == o.style && text == o.text; }
};

// A logical narrative unit (either styled text or an embedded image).
// Presenters wrap Paragraphs into visual lines for their own fonts/margins.
struct Paragraph {
  std::vector<StyledRun> runs;
  bool isOld = false;
  bool isImage = false;
  std::string imagePath;

  static Paragraph makeText(std::vector<StyledRun> r, bool old = false) {
    Paragraph p;
    p.runs = std::move(r);
    p.isOld = old;
    return p;
  }

  static Paragraph makePlain(std::string text, bool old = false) {
    Paragraph p;
    if (!text.empty()) {
      p.runs.emplace_back(std::move(text), TextStyle::Regular);
    }
    p.isOld = old;
    return p;
  }

  static Paragraph makeImage(std::string path, bool old = false) {
    Paragraph p;
    p.isOld = old;
    p.isImage = true;
    p.imagePath = std::move(path);
    return p;
  }

  std::string plainText() const {
    std::string out;
    for (const auto& r : runs) out += r.text;
    return out;
  }

  bool isEmpty() const { return !isImage && runs.empty(); }

  bool operator==(const Paragraph& o) const {
    return isOld == o.isOld && isImage == o.isImage && imagePath == o.imagePath && runs == o.runs;
  }
};

// Parse eenk inline Markdown (* / _ / ** / __) and HTML (<b>, <strong>, <i>,
// <em>, <br>, <br/>, <br />) into styled text runs, stripping tags.
std::vector<StyledRun> parseMarkup(const char* text);

}  // namespace eenk
