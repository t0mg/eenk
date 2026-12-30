#ifdef EENK_ENABLE_ZCODE

#include "ZMachineEngine.h"

#include "i18n/I18n.h"
#include "ui/HeaderWidget.h"
#include "ui/MenuModalWidget.h"
#include "ui/ModalDialogWidget.h"
#include "ui/NeuStyle.h"
#include "ui/QuickMenuWidget.h"
#include "ui/StoryMetadata.h"

#include <BuiltinFonts.h>
#include <EpdFontFamily.h>
#include <FreeInkUI.h>
#include <GfxRenderer.h>

#ifdef PLATFORM_ESP32
#include <Arduino.h>
#else
#include <SDL.h>
#endif

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>

namespace {

constexpr int kSheetPadX = 8;

// Precomputed 10x8 halftoned return-key glyph ("↵") for Option C1c submit tiles.
constexpr uint16_t kHalftoneReturn10x8[8] = {
    0x0001, 0x0002, 0x0081, 0x0102, 0x02AA, 0x0154, 0x0080, 0x0040,
};

std::string trimCopy(const std::string& s) {
  size_t a = 0;
  while (a < s.size() && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
  size_t b = s.size();
  while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
  return s.substr(a, b - a);
}

std::string stemFromPath(const std::string& path) {
  size_t slash = path.find_last_of("/\\");
  std::string base = (slash == std::string::npos) ? path : path.substr(slash + 1);
  size_t dot = base.find_last_of('.');
  if (dot != std::string::npos) base.resize(dot);
  for (char& c : base) {
    if (c == '_' || c == '-') c = ' ';
  }
  if (!base.empty() && base[0] >= 'a' && base[0] <= 'z') {
    base[0] = static_cast<char>(base[0] - 'a' + 'A');
  }
  return base.empty() ? std::string("Story") : base;
}

EpdFontFamily::Style toEpdStyle(eenk::ZParagraphStyle st) {
  switch (st) {
    case eenk::ZParagraphStyle::Bold: return EpdFontFamily::BOLD;
    case eenk::ZParagraphStyle::Italic: return EpdFontFamily::ITALIC;
    case eenk::ZParagraphStyle::BoldItalic: return EpdFontFamily::BOLD_ITALIC;
    default: return EpdFontFamily::REGULAR;
  }
}

void drawTextAligned(GfxRenderer& r, int fontId, int x, int y, int w, int h,
                     const std::string& text, bool black,
                     EpdFontFamily::Style style = EpdFontFamily::REGULAR,
                     int align = 0 /* 0=left, 1=center, 2=right */) {
  if (w <= 0 || text.empty()) return;
  std::string fit = r.truncatedText(fontId, text.c_str(), w, style);
  const int tw = r.getTextWidth(fontId, fit.c_str(), style);
  const int lh = r.getLineHeight(fontId);
  int dx = x;
  if (align == 1) dx = x + std::max(0, (w - tw) / 2);
  else if (align == 2) dx = x + std::max(0, w - tw);
  const int dy = y + std::max(0, (h - lh) / 2);
  r.drawText(fontId, dx, dy, fit.c_str(), black, style);
}

void drawThickLine(GfxRenderer& r, int x1, int y1, int x2, int y2, int width, bool black) {
  if (width <= 1) {
    r.drawLine(x1, y1, x2, y2, black);
    return;
  }
  const int half = width / 2;
  if (std::abs(x2 - x1) >= std::abs(y2 - y1)) {
    for (int d = -half; d < width - half; ++d) {
      r.drawLine(x1, y1 + d, x2, y2 + d, black);
    }
  } else {
    for (int d = -half; d < width - half; ++d) {
      r.drawLine(x1 + d, y1, x2 + d, y2, black);
    }
  }
}

void drawBackArrow(GfxRenderer& r, int x, int y, int h, bool black) {
  const int cy = y + h / 2;
  drawThickLine(r, x, cy, x + 10, cy - 8, 2, black);
  drawThickLine(r, x, cy, x + 10, cy + 8, 2, black);
  drawThickLine(r, x + 2, cy, x + 18, cy, 2, black);
}

void drawHamburgerIcon(GfxRenderer& r, int x, int y, int h, bool black) {
  const int cy = y + h / 2;
  r.fillRect(x, cy - 8, 22, 3, black);
  r.fillRect(x, cy - 1, 22, 3, black);
  r.fillRect(x, cy + 6, 22, 3, black);
}

void popLastUtf8Codepoint(std::string& s) {
  if (s.empty()) return;
  size_t i = s.size();
  do {
    --i;
  } while (i > 0 && (static_cast<uint8_t>(s[i]) & 0xC0u) == 0x80u);
  s.resize(i);
}

// ── FreeInkUI DrawTarget adapter over eenk's GfxRenderer ─────────────────────

class EenkGfxDrawTarget final : public freeink::ui::DrawTarget {
 public:
  explicit EenkGfxDrawTarget(GfxRenderer& renderer) : _r(renderer) {}

  freeink::ui::Size measureText(freeink::ui::FontId font, const char* text,
                                freeink::ui::TextStyle style) const override {
    if (!text) return {};
    const int fid = resolveFont(font);
    const auto st = resolveStyle(style);
    return {static_cast<int16_t>(_r.getTextWidth(fid, text, st)),
            static_cast<int16_t>(_r.getLineHeight(fid))};
  }

  int16_t lineHeight(freeink::ui::FontId font) const override {
    return static_cast<int16_t>(_r.getLineHeight(resolveFont(font)));
  }

  void fill(freeink::ui::Rect rect, freeink::ui::Paint paint, uint8_t radius = 0,
            uint8_t /*corners*/ = freeink::ui::CornersAll) override {
    if (rect.empty() || paint.kind == freeink::ui::PaintKind::None ||
        paint.color == freeink::ui::Color::Transparent) {
      return;
    }
    const bool isBlack = (paint.color == freeink::ui::Color::Black);
    if (paint.kind == freeink::ui::PaintKind::Dither ||
        (paint.color != freeink::ui::Color::Black && paint.color != freeink::ui::Color::White)) {
      _r.fillHalftoneRect(rect.x, rect.y, rect.width, rect.height, true);
    } else if (radius > 0) {
      _r.fillRoundRect(rect.x, rect.y, rect.width, rect.height, radius, isBlack);
    } else {
      _r.fillRect(rect.x, rect.y, rect.width, rect.height, isBlack);
    }
  }

  void stroke(freeink::ui::Rect rect, freeink::ui::Paint paint, uint8_t width,
              uint8_t /*radius*/ = 0, uint8_t /*corners*/ = freeink::ui::CornersAll) override {
    if (rect.empty() || width == 0 || paint.kind == freeink::ui::PaintKind::None) return;
    const bool black = (paint.color != freeink::ui::Color::White);
    for (int t = 0; t < static_cast<int>(width); ++t) {
      _r.drawRect(rect.x + t, rect.y + t, rect.width - t * 2, rect.height - t * 2, black);
    }
  }

  void line(freeink::ui::Point from, freeink::ui::Point to, uint8_t width,
            freeink::ui::Paint paint) override {
    if (paint.kind == freeink::ui::PaintKind::None) return;
    drawThickLine(_r, from.x, from.y, to.x, to.y, width, paint.color != freeink::ui::Color::White);
  }

  void triangle(freeink::ui::Point a, freeink::ui::Point b, freeink::ui::Point c,
                freeink::ui::Paint paint) override {
    if (paint.kind == freeink::ui::PaintKind::None) return;
    const bool black = (paint.color != freeink::ui::Color::White);
    const int minY = std::min({a.y, b.y, c.y});
    const int maxY = std::max({a.y, b.y, c.y});
    const int minX = std::min({a.x, b.x, c.x});
    const int maxX = std::max({a.x, b.x, c.x});
    auto edge = [](int x0, int y0, int x1, int y1, int px, int py) {
      return (px - x0) * (y1 - y0) - (py - y0) * (x1 - x0);
    };
    for (int py = minY; py <= maxY; ++py) {
      for (int px = minX; px <= maxX; ++px) {
        const int e0 = edge(a.x, a.y, b.x, b.y, px, py);
        const int e1 = edge(b.x, b.y, c.x, c.y, px, py);
        const int e2 = edge(c.x, c.y, a.x, a.y, px, py);
        if ((e0 >= 0 && e1 >= 0 && e2 >= 0) || (e0 <= 0 && e1 <= 0 && e2 <= 0)) {
          _r.drawPixel(px, py, black);
        }
      }
    }
  }

  void text(freeink::ui::Rect rect, const char* text, freeink::ui::TextStyle style) override {
    if (!text || !text[0] || rect.empty()) return;
    const int fid = resolveFont(style.font);
    const auto st = resolveStyle(style);
    const bool black = (style.color != freeink::ui::Color::White);
    freeink::ui::layoutText(*this, rect, text, style, [&](const char* lineStr, freeink::ui::Rect lr) {
      _r.drawText(fid, lr.x, lr.y, lineStr, black, st);
    });
  }

  void bitmap(freeink::ui::Rect rect, freeink::ui::BitmapRef bmp,
              freeink::ui::BitmapMode /*mode*/,
              freeink::ui::Paint foreground = freeink::ui::Paint::solid(freeink::ui::Color::Black),
              freeink::ui::Rotation /*rotation*/ = freeink::ui::Rotation::None) override {
    if (!bmp.data || bmp.width <= 0 || bmp.height <= 0) return;
    const bool black = (foreground.color != freeink::ui::Color::White);
    const int rowBytes = (bmp.width + 7) / 8;
    const int ox = rect.x + (rect.width - bmp.width) / 2;
    const int oy = rect.y + (rect.height - bmp.height) / 2;
    for (int py = 0; py < bmp.height; ++py) {
      for (int px = 0; px < bmp.width; ++px) {
        if (bmp.data[py * rowBytes + (px >> 3)] & (0x80u >> (px & 7))) {
          _r.drawPixel(ox + px, oy + py, black);
        }
      }
    }
  }

 private:
  static int resolveFont(freeink::ui::FontId font) {
    if (font == freeink::ui::FONT_SLOT_SMALL) return NeuStyle::FONT_SMALL;
    if (font == freeink::ui::FONT_SLOT_TITLE) return NeuStyle::FONT_BODY_BOLD;
    return NeuStyle::FONT_BODY;
  }

  static EpdFontFamily::Style resolveStyle(freeink::ui::TextStyle style) {
    return style.bold ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR;
  }

  GfxRenderer& _r;
};

freeink::ui::KeyboardLayoutId pickKeyboardLayout(eenk::ZStoryLanguage storyLang) {
  if (storyLang == eenk::ZStoryLanguage::French || I18n::getLanguage() == I18n::Language::FR) {
    return freeink::ui::KeyboardLayoutId::AzertyFr;
  }
  if (storyLang == eenk::ZStoryLanguage::German) {
    return freeink::ui::KeyboardLayoutId::QwertzDe;
  }
  if (storyLang == eenk::ZStoryLanguage::Spanish) {
    return freeink::ui::KeyboardLayoutId::SpanishEs;
  }
  return freeink::ui::KeyboardLayoutId::QwertyEn;
}

constexpr int kNarrativeFontId = 50;

void applyStoryFontToRenderer(GfxRenderer* r, const char* token) {
  if (!r) return;
  const BuiltinFontEntry* e = (token && token[0]) ? findBuiltinByToken(token) : nullptr;
  if (!e) e = getBuiltinByIndex(kDefaultBuiltinFontIndex);
  if (!e || !e->regular) return;

  static EpdFont s_r(e->regular), s_b(e->regular), s_it(e->regular), s_bi(e->regular);
  static EpdFontFamily s_fam(&s_r, &s_b, &s_it, &s_bi);
  const EpdFontData* reg = e->regular;
  s_r = EpdFont(reg);
  s_b = EpdFont(e->bold ? e->bold : reg);
  s_it = EpdFont(e->italic ? e->italic : reg);
  s_bi = EpdFont(e->boldItalic ? e->boldItalic : (e->bold ? e->bold : reg));
  s_fam = EpdFontFamily(&s_r, &s_b, &s_it, &s_bi);
  r->removeStreamingFont(kNarrativeFontId);
  r->insertFont(kNarrativeFontId, s_fam);
}

}  // namespace

// ── Construction & Setup ─────────────────────────────────────────────────────

ZMachineEngine::ZMachineEngine(IDisplay& display, IInput& input, IStorage& storage)
    : _display(display), _input(input), _storage(storage) {
  applyStoryFontToRenderer(_display.getRenderer(), _settings.storyFont);
}

void ZMachineEngine::applySettings(const AppSettings& settings) {
  _settings = settings;
  applyStoryFontToRenderer(_display.getRenderer(), _settings.storyFont);
  _wrapCache.clear();
  _cachedWrapWidth = 0;
}

int ZMachineEngine::narrativeFontId() const {
  return kNarrativeFontId;
}

int ZMachineEngine::narrativeLineHeight() const {
  auto* r = _display.getRenderer();
  if (!r) return 24;
  return r->getLineHeight(narrativeFontId()) + 6;
}

int ZMachineEngine::marginX() const {
  return (_settings.marginPx >= 8 && _settings.marginPx <= 40) ? static_cast<int>(_settings.marginPx)
                                                               : 16;
}

// ── Story Loading & Quetzal Persistence ──────────────────────────────────────

bool ZMachineEngine::loadStoryFromPath(const char* storyPath) {
  if (!storyPath || !storyPath[0]) return false;
  std::size_t rawSize = 0;
  const unsigned char* raw = _storage.readFileBinary(storyPath, &rawSize);
  if (!raw || rawSize < 64) {
    if (raw) _storage.freeBuffer(raw);
    return false;
  }
  bool ok = loadStoryFromMemory(raw, rawSize, storyPath);
  _storage.freeBuffer(raw);
  return ok;
}

bool ZMachineEngine::loadStoryFromMemory(const uint8_t* data, size_t size, const char* storyPath) {
  if (!data || size < 64) return false;
  _storyPath = storyPath ? std::string(storyPath) : std::string();
  _savePath.clear();
  if (!_storyPath.empty()) {
    char saveBuf[256] = {};
    StoryMetadata::getSavePath(_storyPath.c_str(), saveBuf, sizeof(saveBuf));
    _savePath = saveBuf;
  }

  _wrapCache.clear();
  _visualLines.clear();
  _activeTab = SheetTab::Move;
  _actionsPage = 0;
  _wordsPage = 0;
  _scrollY = 0;
  _totalContentH = 0;
  _lastTurnFirstLine = 0;
  _dirtySave = false;
  _done = false;
  _shouldSleep = false;

  std::vector<uint8_t> bytes(data, data + size);
#ifdef PLATFORM_ESP32
  const uint32_t seed = static_cast<uint32_t>(millis()) ^ 0xA5A55A5Au;
#else
  const uint32_t seed = 42u;
#endif
  if (!_session.loadFromBuffer(std::move(bytes), stemFromPath(_storyPath), seed, 50, 20, 8)) {
    return false;
  }

  bool resumed = false;
  if (!_savePath.empty() && _storage.fileExists(_savePath.c_str())) {
    if (loadSavedProgress()) {
      resumed = true;
      advanceVM(false);
      if (_session.vm().status() == eenk::ZStepStatus::NeedLineInput) {
        _session.appendNote(I18n::tr(StrId::Z_NOTE_RESUMED));
        if (_session.vm().submitLine(_session.lexicon().lookCommand())) {
          advanceVM(false);
        }
      }
    }
  }
  if (!resumed) {
    advanceVM(false);
  }

  renderFull(true);
  return true;
}

bool ZMachineEngine::saveProgress() {
  if (_savePath.empty() || !_session.vm().isLoaded()) return false;
  std::vector<uint8_t> qtz;
  if (!_session.exportSave(qtz) || qtz.empty()) return false;
  if (_storage.writeFileBinary(_savePath.c_str(), qtz.data(), qtz.size())) {
    _dirtySave = false;
    return true;
  }
  return false;
}

bool ZMachineEngine::loadSavedProgress() {
  if (_savePath.empty()) return false;
  std::size_t sz = 0;
  const unsigned char* raw = _storage.readFileBinary(_savePath.c_str(), &sz);
  if (!raw || sz < 16) {
    if (raw) _storage.freeBuffer(raw);
    return false;
  }
  bool ok = _session.importSave(raw, sz);
  _storage.freeBuffer(raw);
  return ok;
}

// ── VM Stepping ──────────────────────────────────────────────────────────────

void ZMachineEngine::advanceVM(bool showDot) {
  eenk::ZSessionCallbacks cb{};
  cb.user = this;
  cb.onBusy = showDot ? +[](void* u) {
    static_cast<ZMachineEngine*>(u)->showLoadingDot();
  } : nullptr;
  cb.onSave = +[](void* u) -> bool {
    return static_cast<ZMachineEngine*>(u)->saveProgress();
  };
  cb.onRestore = +[](void* u) -> bool {
    return static_cast<ZMachineEngine*>(u)->loadSavedProgress();
  };
  _session.advance(&cb);
}

void ZMachineEngine::showLoadingDot() {
  auto* r = _display.getRenderer();
  if (!r) return;
  SheetGeometry g = computeGeometry();
  const int gap = 6;
  const int delW = 46;
  const int sendW = 48;
  const int sendX = _display.getWidth() - kSheetPadX - sendW;
  const int delX = sendX - gap - delW;
  const int boxX = kSheetPadX;
  const int boxW = std::max(80, delX - gap - boxX);

  const int dotSize = 8;
  const int dx = boxX + boxW - 14 - dotSize;
  const int dy = g.cmdBarY + (g.cmdBarH - dotSize) / 2;
  r->fillRect(dx, dy, dotSize, dotSize, true);
  _display.present();
}

void ZMachineEngine::executeCommand(const std::string& rawCmd) {
  if (trimCopy(rawCmd).empty()) return;

  eenk::ZSessionCallbacks cb{};
  cb.user = this;
  cb.onBusy = +[](void* u) { static_cast<ZMachineEngine*>(u)->showLoadingDot(); };
  cb.onSave = +[](void* u) -> bool { return static_cast<ZMachineEngine*>(u)->saveProgress(); };
  cb.onRestore = +[](void* u) -> bool { return static_cast<ZMachineEngine*>(u)->loadSavedProgress(); };

  _actionsPage = 0;
  _wordsPage = 0;
  if (_session.submitCommand(rawCmd, I18n::tr(StrId::Z_NOTE_UNDID), &cb)) {
    _dirtySave = true;
  }
  renderFull(false);
  if (_dirtySave) saveProgress();
}

void ZMachineEngine::executeSingleChar(uint8_t zscii) {
  eenk::ZSessionCallbacks cb{};
  cb.user = this;
  cb.onBusy = +[](void* u) { static_cast<ZMachineEngine*>(u)->showLoadingDot(); };
  cb.onSave = +[](void* u) -> bool { return static_cast<ZMachineEngine*>(u)->saveProgress(); };
  cb.onRestore = +[](void* u) -> bool { return static_cast<ZMachineEngine*>(u)->loadSavedProgress(); };

  if (_session.submitChar(zscii, &cb)) {
    _dirtySave = true;
    renderFull(false);
    if (_dirtySave) saveProgress();
  }
}

// ── Layout & Transcript Word-Wrapping ────────────────────────────────────────

ZMachineEngine::SheetGeometry ZMachineEngine::computeGeometry() const {
  SheetGeometry g{};
  auto* r = _display.getRenderer();
  const int w = _display.getWidth();
  const int h = _display.getHeight();
  const int bodyH = r ? r->getLineHeight(NeuStyle::FONT_BODY) : 20;
  const int smallH = r ? r->getLineHeight(NeuStyle::FONT_SMALL) : 16;

  g.topBarH = HeaderWidget::HEIGHT;
  const bool charMode = (_session.vm().status() == eenk::ZStepStatus::NeedCharInput);
  const int sheetH = charMode ? 158 : std::max(280, std::min(324, (h * 40) / 100));
  g.sheetY = h - sheetH;

  const auto& uLines = _session.vm().upperWindowLines();
  int lastNonEmpty = 0;
  for (size_t i = 1; i < uLines.size(); ++i) {
    if (!trimCopy(uLines[i]).empty()) lastNonEmpty = static_cast<int>(i);
  }
  const int maxUpperH = std::max(0, g.sheetY - (g.topBarH + 1) - 4);
  if (lastNonEmpty > 0) {
    int capLines = charMode ? lastNonEmpty : std::min(lastNonEmpty, 5);
    g.upperH = std::min(maxUpperH, capLines * (smallH + 2) + 6);
  }

  g.vpTop = g.topBarH + 1 + g.upperH + 6;
  g.vpBot = g.sheetY - 4;

  g.deckX = kSheetPadX;
  g.deckW = std::max(120, w - kSheetPadX * 2);

  if (charMode) {
    g.cmdBarY = g.sheetY;
    g.cmdBarH = 0;
    g.autoStripY = g.sheetY;
    g.autoStripH = 0;
    g.tabBarY = g.sheetY + 6;
    g.tabBarH = std::max(28, smallH + 8);
    g.deckY = g.tabBarY + g.tabBarH;
    g.deckH = std::max(96, h - g.deckY);
    g.gridX = g.deckX;
    g.gridW = g.deckW;
    g.gridY = g.deckY + 6;
    g.gridH = std::max(84, h - g.gridY - 8);
    return g;
  }

  g.cmdBarY = g.sheetY + 8;
  g.cmdBarH = std::max(36, bodyH + 10);
  g.autoStripY = g.cmdBarY + g.cmdBarH + 7;
  g.autoStripH = std::max(32, smallH + 12);
  g.tabBarY = g.autoStripY + g.autoStripH + 6;
  g.tabBarH = std::max(30, smallH + 10);

  g.deckY = g.tabBarY + g.tabBarH;
  g.deckH = std::max(120, h - g.deckY);
  g.gridX = kSheetPadX;
  g.gridW = std::max(120, w - kSheetPadX * 2);
  g.gridY = g.deckY + 8;
  g.gridH = std::max(112, h - g.gridY - 8);
  return g;
}

void ZMachineEngine::wrapParagraph(const eenk::ZParagraph& p, int maxWidth,
                                   std::vector<VisualLine>& outLines) const {
  auto* r = _display.getRenderer();
  if (!r) return;
  const int fid = narrativeFontId();
  const int lh = narrativeLineHeight();
  const auto epdStyle = toEpdStyle(p.style);

  if (p.text.empty()) {
    VisualLine blank{};
    blank.isBlank = true;
    blank.isOld = p.isOld;
    blank.height = std::max(8, lh / 2);
    outLines.push_back(std::move(blank));
    return;
  }

  const int spaceW = std::max(4, r->getSpaceWidth(fid));
  std::vector<std::string> rawWords;
  size_t i = 0;
  while (i < p.text.size()) {
    while (i < p.text.size() && p.text[i] == ' ') ++i;
    size_t j = i;
    while (j < p.text.size() && p.text[j] != ' ') ++j;
    if (j > i) rawWords.push_back(p.text.substr(i, j - i));
    i = j;
  }

  VisualLine cur{};
  cur.style = p.style;
  cur.isCommandEcho = p.isCommandEcho;
  cur.isOld = p.isOld;
  cur.height = lh;
  int curX = 0;

  for (const auto& tok : rawWords) {
    int tw = r->getTextWidth(fid, tok.c_str(), epdStyle);
    int need = (cur.spans.empty() ? 0 : spaceW) + tw;
    if (!cur.spans.empty() && curX + need > maxWidth) {
      outLines.push_back(std::move(cur));
      cur = VisualLine{};
      cur.style = p.style;
      cur.isCommandEcho = p.isCommandEcho;
      cur.isOld = p.isOld;
      cur.height = lh;
      curX = 0;
    }
    if (!cur.spans.empty()) curX += spaceW;

    WordSpan sp{};
    sp.text = tok;
    sp.x = curX;
    sp.w = tw;
    if (!p.isCommandEcho) {
      std::string cand = eenk::ZLexicon::normalizeToken(tok);
      if (!cand.empty() && _session.lexicon().isDictionaryWord(_session.vm(), cand) &&
          !_session.lexicon().isStopWord(cand)) {
        sp.tappable = true;
        sp.dictWord = std::move(cand);
      }
    }
    cur.spans.push_back(std::move(sp));
    curX += tw;
  }
  if (!cur.spans.empty()) {
    outLines.push_back(std::move(cur));
  }
}

void ZMachineEngine::rebuildTranscriptLayout() {
  const int mx = marginX();
  const int maxW = std::max(80, _display.getWidth() - mx * 2);
  const int fid = narrativeFontId();
  const int lh = narrativeLineHeight();
  if (_cachedWrapWidth != maxW || _cachedWrapFontId != fid || _cachedWrapLineH != lh) {
    _wrapCache.clear();
    _cachedWrapWidth = maxW;
    _cachedWrapFontId = fid;
    _cachedWrapLineH = lh;
  }

  _visualLines.clear();
  _totalContentH = 0;
  _lastTurnFirstLine = 0;

  const auto& paras = _session.paragraphs();
  std::vector<ParaWrapCache> nextCache;
  nextCache.reserve(paras.size());

  bool foundNew = false;
  for (const auto& p : paras) {
    if (!foundNew && !p.isOld) {
      _lastTurnFirstLine = _visualLines.size();
      foundNew = true;
    }

    std::vector<VisualLine> lines;
    bool hit = false;
    for (auto& c : _wrapCache) {
      if (c.id == p.id) {
        lines = std::move(c.lines);
        hit = true;
        break;
      }
    }
    if (!hit) {
      wrapParagraph(p, maxW, lines);
    }
    for (auto& vl : lines) {
      vl.isOld = p.isOld;
      _totalContentH += vl.height;
      _visualLines.push_back(vl);
    }
    nextCache.push_back(ParaWrapCache{p.id, std::move(lines)});
  }
  _wrapCache = std::move(nextCache);
}

void ZMachineEngine::scrollToTurnStart(size_t firstLine) {
  SheetGeometry g = computeGeometry();
  const int vpH = std::max(1, g.vpBot - g.vpTop);
  int yOfFirst = 0;
  for (size_t i = 0; i < firstLine && i < _visualLines.size(); ++i) {
    yOfFirst += _visualLines[i].height;
  }
  const int maxScroll = std::max(0, _totalContentH - vpH);
  _scrollY = (_totalContentH - yOfFirst <= vpH) ? maxScroll : std::min(yOfFirst, maxScroll);
}

// ── Vector Icons & Option C1c Controls ───────────────────────────────────────

void ZMachineEngine::drawCornerReturnGlyph(int x, int y, int w, int h) const {
  auto* r = _display.getRenderer();
  if (!r || w < 22 || h < 20) return;
  const int gx = x + w - 13;
  const int gy = y + h - 11;
  for (int row = 0; row < 8; ++row) {
    uint16_t bits = kHalftoneReturn10x8[row];
    for (int col = 0; col < 10; ++col) {
      if (bits & (1u << (9 - col))) {
        r->drawPixel(gx + col, gy + row, true);
      }
    }
  }
}

void ZMachineEngine::drawEyeIcon(int x, int y, int w, int h) const {
  auto* r = _display.getRenderer();
  if (!r) return;
  const int cx = x + w / 2;
  const int cy = y + h / 2;
  const int rx = std::min(12, std::max(8, (w - 16) / 2));
  const int ry = 6;
  int prevX = cx - rx;
  int prevTop = cy;
  int prevBot = cy;
  for (int dx = -rx + 2; dx <= rx; dx += 2) {
    int num = (rx * rx - dx * dx) * ry;
    int dy = (num + (rx * rx) / 2) / (rx * rx);
    int px = cx + dx;
    drawThickLine(*r, prevX, prevTop, px, cy - dy, 2, true);
    drawThickLine(*r, prevX, prevBot, px, cy + dy, 2, true);
    prevX = px;
    prevTop = cy - dy;
    prevBot = cy + dy;
  }
  r->fillRect(cx - 2, cy - 2, 5, 5, true);
}

void ZMachineEngine::drawBackspaceIcon(int x, int y, int w, int h, bool disabled) const {
  auto* r = _display.getRenderer();
  if (!r) return;
  const int cx = x + w / 2;
  const int cy = y + h / 2;
  const int iw = 18;
  const int ih = 12;
  const int x0 = cx - iw / 2;
  const int y0 = cy - ih / 2;
  const int tipX = x0;
  const int shoulderX = x0 + 6;
  const int x1 = x0 + iw;
  const int y1 = y0 + ih;

  if (disabled) r->setHalftone(true);
  drawThickLine(*r, tipX, cy, shoulderX, y0, 2, true);
  drawThickLine(*r, tipX, cy, shoulderX, y1, 2, true);
  drawThickLine(*r, shoulderX, y0, x1, y0, 2, true);
  drawThickLine(*r, shoulderX, y1, x1, y1, 2, true);
  drawThickLine(*r, x1, y0, x1, y1, 2, true);
  const int xc = (shoulderX + x1) / 2;
  drawThickLine(*r, xc - 3, cy - 3, xc + 3, cy + 3, 2, true);
  drawThickLine(*r, xc + 3, cy - 3, xc - 3, cy + 3, 2, true);
  if (disabled) r->setHalftone(false);
}

void ZMachineEngine::drawReturnIcon(int x, int y, int w, int h, bool disabled) const {
  auto* r = _display.getRenderer();
  if (!r) return;
  const int cx = x + w / 2;
  const int cy = y + h / 2;
  const int xL = cx - 7;
  const int xR = cx + 7;
  const int yTop = cy - 5;
  const int yMid = cy + 2;

  if (disabled) r->setHalftone(true);
  drawThickLine(*r, xR, yTop, xR, yMid, 2, true);
  drawThickLine(*r, xL, yMid, xR, yMid, 2, true);
  drawThickLine(*r, xL, yMid, xL + 4, yMid - 4, 2, true);
  drawThickLine(*r, xL, yMid, xL + 4, yMid + 4, 2, true);
  if (disabled) r->setHalftone(false);
}

void ZMachineEngine::drawChipButton(int x, int y, int w, int h, const std::string& label,
                                    bool submit, int fontId) const {
  auto* r = _display.getRenderer();
  if (!r) return;
  r->fillRect(x, y, w, h, false);  // crisp white tile on black deck
  const int padX = (w >= 54) ? 5 : 2;
  drawTextAligned(*r, fontId, x + padX, y, w - padX * 2, h, label, true,
                  submit ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR, 1);
  if (submit) {
    drawCornerReturnGlyph(x, y, w, h);
  }
}

void ZMachineEngine::drawPillButton(int x, int y, int w, int h, const std::string& label,
                                    bool submit, int fontId) const {
  auto* r = _display.getRenderer();
  if (!r) return;
  const int rad = std::min(12, h / 2);
  r->fillRoundRect(x, y, w, h, rad, false);  // white rounded pill on black deck
  const int padX = std::max(6, rad / 2 + 2);
  drawTextAligned(*r, fontId, x + padX, y, w - padX * 2, h, label, true,
                  submit ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR, 1);
}

void ZMachineEngine::drawPagerButton(int x, int y, int w, int h, int page, int totalPages) const {
  auto* r = _display.getRenderer();
  if (!r) return;
  r->fillRect(x, y, w, h, true);
  r->drawRect(x, y, w, h, false);
  r->drawRect(x + 1, y + 1, w - 2, h - 2, false);
  char buf[24];
  std::snprintf(buf, sizeof(buf), "%d/%d", page, totalPages);
  const int tw = r->getTextWidth(NeuStyle::FONT_SMALL, buf, EpdFontFamily::BOLD);
  const int triW = 6;
  const int gap = 6;
  const int totalW = tw + gap + triW;
  const int startX = x + std::max(6, (w - totalW) / 2);
  const int lh = r->getLineHeight(NeuStyle::FONT_SMALL);
  r->drawText(NeuStyle::FONT_SMALL, startX, y + std::max(0, (h - lh) / 2), buf, false,
              EpdFontFamily::BOLD);
  r->drawTriangleIcon(startX + tw + gap, y + h / 2 - 4, 8, false);
}

// ── Screen Rendering ─────────────────────────────────────────────────────────

void ZMachineEngine::drawTopBar(const SheetGeometry& g) {
  auto* r = _display.getRenderer();
  if (!r) return;
  const int w = _display.getWidth();
  const int barH = g.topBarH;

  r->fillRect(0, 0, w, barH, true);
  drawBackArrow(*r, 14, 0, barH, false);
  _backBtnRect = RectHit{0, 0, 48, barH + 8};

  const int menuIconX = w - 14 - 22;
  drawHamburgerIcon(*r, menuIconX, 0, barH, false);
  _menuBtnRect = RectHit{menuIconX - 18, 0, w - (menuIconX - 18), barH + 8};

  auto sl = _session.vm().getStatusLine();
  char metaBuf[24] = {};
  if (sl.valid) {
    if (sl.isTimeGame) {
      std::snprintf(metaBuf, sizeof(metaBuf), "%02d:%02d",
                    static_cast<int>(sl.scoreOrHours), static_cast<int>(sl.movesOrMins));
    } else {
      std::snprintf(metaBuf, sizeof(metaBuf), "%d", static_cast<int>(sl.scoreOrHours));
    }
  }
  int rightX = menuIconX - 12;
  if (metaBuf[0]) {
    const int mw = r->getTextWidth(NeuStyle::FONT_SMALL, metaBuf, EpdFontFamily::REGULAR);
    drawTextAligned(*r, NeuStyle::FONT_SMALL, rightX - mw - 4, 0, mw + 4, barH, metaBuf,
                    false, EpdFontFamily::REGULAR, 2);
    rightX -= (mw + 14);
  }

  const int titleX = 44;
  drawTextAligned(*r, NeuStyle::FONT_BODY, titleX, 0, std::max(60, rightX - titleX), barH,
                  _session.currentLocation(), false, EpdFontFamily::BOLD, 0);
}

void ZMachineEngine::drawUpperWindow(const SheetGeometry& g) {
  auto* r = _display.getRenderer();
  if (!r || g.upperH <= 0) return;
  const int w = _display.getWidth();
  const int smallH = r->getLineHeight(NeuStyle::FONT_SMALL);
  const auto& uLines = _session.vm().upperWindowLines();

  int y = g.topBarH + 3;
  for (size_t i = 1; i < uLines.size(); ++i) {
    if (y + smallH > g.topBarH + g.upperH) break;
    std::string trimmed = trimCopy(uLines[i]);
    if (!trimmed.empty()) {
      drawTextAligned(*r, NeuStyle::FONT_SMALL, 12, y, w - 24, smallH, trimmed, true,
                      EpdFontFamily::REGULAR, 0);
    }
    y += smallH + 2;
  }
  r->fillRect(12, g.topBarH + g.upperH, w - 24, 1, true);
}

void ZMachineEngine::drawTranscript(const SheetGeometry& g) {
  auto* r = _display.getRenderer();
  if (!r) return;
  const int w = _display.getWidth();
  const int mx = marginX();
  const int fid = narrativeFontId();
  const int vpTop = g.vpTop;
  const int vpBot = g.vpBot;
  const int vpH = std::max(1, vpBot - vpTop);

  r->fillRect(0, vpTop, w, vpBot - vpTop, false);
  _proseHits.clear();
  _scrollUpRect = RectHit{};
  _scrollDownRect = RectHit{};

  const int maxScroll = std::max(0, _totalContentH - vpH);
  if (_scrollY > maxScroll) _scrollY = maxScroll;
  if (_scrollY < 0) _scrollY = 0;

  int y = vpTop - _scrollY;
  const int fontH = r->getLineHeight(fid);
  for (const auto& vl : _visualLines) {
    const int lh = vl.height;
    if (y + lh <= vpTop) {
      y += lh;
      continue;
    }
    if (y >= vpBot) break;
    if (y < vpTop || y + lh > vpBot) {
      y += lh;
      continue;
    }

    if (!vl.isBlank) {
      const auto st = toEpdStyle(vl.style);
      if (vl.isOld) r->setHalftone(true);
      for (const auto& sp : vl.spans) {
        const int sx = mx + sp.x;
        r->drawText(fid, sx, y, sp.text.c_str(), true, st);
        if (sp.tappable) {
          const int uy = std::min(vpBot - 2, y + fontH + 1);
          for (int dx = 0; dx < sp.w; dx += 4) {
            const int seg = std::min(2, sp.w - dx);
            r->fillRect(sx + dx, uy, seg, 1, true);
          }
          _proseHits.push_back(ProseWordHit{RectHit{sx - 2, y - 2, sp.w + 4, lh + 4}, sp.dictWord});
        }
      }
      if (vl.isOld) r->setHalftone(false);
    }
    y += lh;
  }

  if (_scrollY > 0) {
    r->drawUpTriangleIcon(w - 18, vpTop + 4, 8, true);
    _scrollUpRect = RectHit{w - 40, vpTop, 40, 36};
  }
  if (_scrollY < maxScroll) {
    r->drawDownTriangleIcon(w - 18, vpBot - 14, 8, true);
    _scrollDownRect = RectHit{w - 40, vpBot - 36, 40, 36};
  }
}

void ZMachineEngine::drawCommandAndAutoStrip(const SheetGeometry& g) {
  auto* r = _display.getRenderer();
  if (!r) return;
  const int w = _display.getWidth();
  const int gap = 6;
  const int delW = 46;
  const int sendW = 48;
  const int sendX = w - kSheetPadX - sendW;
  const int delX = sendX - gap - delW;
  const int boxX = kSheetPadX;
  const int boxW = std::max(80, delX - gap - boxX);

  const std::string& cmdBuf = _session.commandBuffer();
  const bool hasCmd = !trimCopy(cmdBuf).empty();

  // Borderless white command bar on black deck
  r->fillRect(boxX, g.cmdBarY, boxW, g.cmdBarH, false);
  if (cmdBuf.empty()) {
    r->setHalftone(true);
    drawTextAligned(*r, NeuStyle::FONT_BODY, boxX + 10, g.cmdBarY, boxW - 20, g.cmdBarH,
                    I18n::tr(StrId::Z_PROMPT_PLACEHOLDER), true, EpdFontFamily::REGULAR, 0);
    r->setHalftone(false);
  } else {
    drawTextAligned(*r, NeuStyle::FONT_BODY, boxX + 10, g.cmdBarY, boxW - 20, g.cmdBarH,
                    "> " + cmdBuf, true, EpdFontFamily::BOLD, 0);
  }
  _cmdBarHits.push_back(ChipHit{RectHit{boxX, g.cmdBarY, boxW, g.cmdBarH}, "kb", "KB", ""});

  // Backspace tile
  r->fillRect(delX, g.cmdBarY, delW, g.cmdBarH, false);
  drawBackspaceIcon(delX, g.cmdBarY, delW, g.cmdBarH, cmdBuf.empty());
  _cmdBarHits.push_back(ChipHit{RectHit{delX, g.cmdBarY, delW, g.cmdBarH}, "bs", "DEL", ""});

  // Return / submit tile
  r->fillRect(sendX, g.cmdBarY, sendW, g.cmdBarH, false);
  drawReturnIcon(sendX, g.cmdBarY, sendW, g.cmdBarH, !hasCmd);
  _cmdBarHits.push_back(ChipHit{RectHit{sendX, g.cmdBarY, sendW, g.cmdBarH}, "send", "GO", ""});

  // Smart Strip: 4 rare white rounded pills on black deck
  auto stripWords = _session.buildSmartStripChips(4);
  if (!stripWords.empty()) {
    const int n = static_cast<int>(stripWords.size());
    const int totalW = w - kSheetPadX * 2;
    const int slotW = (totalW - gap * (n - 1)) / n;
    const std::string role = _session.isSmartStripReplaceMode() ? "auto" : "smart";
    for (int i = 0; i < n; ++i) {
      int sx = kSheetPadX + i * (slotW + gap);
      int sw = (i == n - 1) ? (kSheetPadX + totalW - sx) : slotW;
      const std::string& word = stripWords[static_cast<size_t>(i)];
      bool isInstantYN = (cmdBuf.empty() &&
                          (word == _session.lexicon().yesWord() ||
                           word == _session.lexicon().noWord()));
      drawPillButton(sx, g.autoStripY, sw, g.autoStripH, word, isInstantYN, NeuStyle::FONT_SMALL);
      _cmdBarHits.push_back(ChipHit{RectHit{sx, g.autoStripY, sw, g.autoStripH}, role, word, word});
    }
  }
}

void ZMachineEngine::drawTabBar(const SheetGeometry& g) {
  auto* r = _display.getRenderer();
  if (!r) return;
  const int w = _display.getWidth();

  struct TabSpec { SheetTab tab; StrId id; const char* key; };
  static constexpr TabSpec kTabs[4] = {
      {SheetTab::Move, StrId::Z_TAB_MOVE, "move"},
      {SheetTab::Actions, StrId::Z_TAB_ACTIONS, "actions"},
      {SheetTab::Words, StrId::Z_TAB_WORDS, "words"},
      {SheetTab::History, StrId::Z_TAB_HISTORY, "history"},
  };

  constexpr int kBarH = 4;
  constexpr int kTabGap = 6;
  const int slotW = (g.deckW - kTabGap * 3) / 4;
  const int labelAreaH = std::max(16, g.tabBarH - kBarH);

  for (int i = 0; i < 4; ++i) {
    const int x0 = g.deckX + i * (slotW + kTabGap);
    const int x1 = (i == 3) ? (g.deckX + g.deckW) : (x0 + slotW);
    const int tw = x1 - x0;
    const bool active = (_activeTab == kTabs[i].tab);
    const char* label = I18n::tr(kTabs[i].id);

    drawTextAligned(*r, NeuStyle::FONT_SMALL, x0 + 4, g.tabBarY, tw - 8, labelAreaH, label,
                    false, active ? EpdFontFamily::BOLD : EpdFontFamily::REGULAR, 1);
    if (active) {
      r->fillRect(x0 + 6, g.tabBarY + g.tabBarH - kBarH, std::max(8, tw - 12), kBarH, false);
    }

    const int hitX0 = (i == 0) ? 0 : (x0 - kTabGap / 2);
    const int hitX1 = (i == 3) ? w : (x1 + (kTabGap - kTabGap / 2));
    _sheetHits.push_back(ChipHit{RectHit{hitX0, g.tabBarY, hitX1 - hitX0, g.tabBarH + 4},
                                 "tab", label, kTabs[i].key});
  }
}

void ZMachineEngine::drawPaletteGrid(const SheetGeometry& g) {
  auto* r = _display.getRenderer();
  if (!r) return;
  const int screenW = _display.getWidth();
  const int screenH = _display.getHeight();
  const int gx = g.gridX;
  const int totalW = g.gridW;
  const int gap = 6;

  auto makeGridHitRect = [&](int cx, int cy, int cw, int ch, int row, int col,
                             int rows, int cols, int cellGap, int deckTopY,
                             int sw, int sh) -> RectHit {
    const int halfGap = cellGap / 2;
    const int x0 = (col == 0) ? 0 : (cx - halfGap);
    const int x1 = (col == cols - 1) ? sw : (cx + cw + (cellGap - halfGap));
    const int y0 = (row == 0) ? (deckTopY + 2) : (cy - halfGap);
    const int y1 = (row == rows - 1) ? sh : (cy + ch + (cellGap - halfGap));
    return RectHit{x0, y0, std::max(1, x1 - x0), std::max(1, y1 - y0)};
  };

  if (_session.vm().status() == eenk::ZStepStatus::NeedCharInput) {
    const auto& lex = _session.lexicon();
    char yesChar[2] = {
        lex.yesWord().empty()
            ? 'y'
            : static_cast<char>(std::tolower(static_cast<unsigned char>(lex.yesWord()[0]))),
        '\0'};
    char yesLabel[2] = {
        static_cast<char>(std::toupper(static_cast<unsigned char>(yesChar[0]))), '\0'};

    const int row0H = std::max(40, (g.gridH - gap) * 52 / 100);
    const int row1H = std::max(36, g.gridH - gap - row0H);
    const int row0Y = g.gridY;
    const int row1Y = g.gridY + row0H + gap;

    const int ynW = std::max(72, (totalW - gap * 2) * 22 / 100);
    const int contW = totalW - gap * 2 - ynW * 2;
    const int x0 = gx;
    const int x1 = x0 + contW + gap;
    const int x2 = x1 + ynW + gap;
    const int w2 = gx + totalW - x2;
    const char* contLabel = I18n::tr(StrId::Z_BTN_CONTINUE);

    struct Row0Cell { int x; int w; const char* label; const char* val; };
    const Row0Cell row0[3] = {
        {x0, contW, contLabel, "\r"},
        {x1, ynW, yesLabel, yesChar},
        {x2, w2, "N", "n"},
    };
    for (int c = 0; c < 3; ++c) {
      drawChipButton(row0[c].x, row0Y, row0[c].w, row0H, row0[c].label, true, NeuStyle::FONT_BODY);
      _sheetHits.push_back(ChipHit{
          makeGridHitRect(row0[c].x, row0Y, row0[c].w, row0H, 0, c, 2, 3, gap, g.deckY, screenW, screenH),
          "key", row0[c].label, row0[c].val});
    }

    struct Row1Cell { const char* label; const char* val; };
    static constexpr Row1Cell kRow1[5] = {
        {"SPACE", " "}, {"1", "1"}, {"2", "2"}, {"3", "3"}, {"Q", "q"},
    };
    const int cellW1 = (totalW - gap * 4) / 5;
    for (int c = 0; c < 5; ++c) {
      int cx = gx + c * (cellW1 + gap);
      int cw = (c == 4) ? (gx + totalW - cx) : cellW1;
      drawChipButton(cx, row1Y, cw, row1H, kRow1[c].label, true, NeuStyle::FONT_SMALL);
      _sheetHits.push_back(ChipHit{
          makeGridHitRect(cx, row1Y, cw, row1H, 1, c, 2, 5, gap, g.deckY, screenW, screenH),
          "key", kRow1[c].label, kRow1[c].val});
    }
    return;
  }

  if (_activeTab == SheetTab::Move) {
    const auto& slots = _session.lexicon().movePalette();
    const bool immediateMove = _session.commandBuffer().empty();

    static constexpr int kCompassIdx[9] = {0, 1, 2, 4, 5, 6, 8, 9, 10};
    const int sq = std::max(44, (g.gridH - gap * 2) / 3);
    const int compassW = sq * 3 + gap * 2;
    const int compassX = gx;
    const int sepGap = 18;
    const int splitMidX = compassX + compassW + sepGap / 2;
    const int rightX = compassX + compassW + sepGap;
    const int rightW = std::max(120, (gx + totalW) - rightX);

    for (int i = 0; i < 9; ++i) {
      const size_t si = static_cast<size_t>(kCompassIdx[i]);
      if (si >= slots.size()) continue;
      const auto& slot = slots[si];
      const bool cardinal = (i == 1 || i == 3 || i == 5 || i == 7);
      const int row = i / 3, col = i % 3;
      const int cx = compassX + col * (sq + gap);
      const int cy = g.gridY + row * (sq + gap);
      if (i == 4) {
        r->fillRect(cx, cy, sq, sq, false);
        drawEyeIcon(cx, cy, sq, sq - (immediateMove ? 2 : 0));
        if (immediateMove) drawCornerReturnGlyph(cx, cy, sq, sq);
      } else {
        drawChipButton(cx, cy, sq, sq, slot.label, immediateMove,
                       cardinal ? NeuStyle::FONT_BODY : NeuStyle::FONT_SMALL);
      }
      _sheetHits.push_back(ChipHit{
          makeGridHitRect(cx, cy, sq, sq, row, col, 3, 3, gap, g.deckY, splitMidX, screenH),
          "move", slot.label, slot.command});
    }

    static constexpr int kRightTopIdx[4] = {3, 11, 7, 15};
    const int col2W = (rightW - gap) / 2;
    for (int i = 0; i < 4; ++i) {
      const size_t si = static_cast<size_t>(kRightTopIdx[i]);
      if (si >= slots.size()) continue;
      const auto& slot = slots[si];
      const int row = i / 2, col = i % 2;
      const int cx = rightX + col * (col2W + gap);
      const int cw = (col == 1) ? (rightX + rightW - cx) : col2W;
      const int cy = g.gridY + row * (sq + gap);
      drawChipButton(cx, cy, cw, sq, slot.label, immediateMove, NeuStyle::FONT_SMALL);
      RectHit hit = makeGridHitRect(cx, cy, cw, sq, row, col, 3, 2, gap, g.deckY, screenW, screenH);
      if (col == 0) {
        const int x1 = hit.x + hit.w;
        hit.x = splitMidX;
        hit.w = std::max(1, x1 - hit.x);
      }
      _sheetHits.push_back(ChipHit{hit, "move", slot.label, slot.command});
    }

    static constexpr int kRightBotIdx[3] = {12, 13, 14};
    const int col3W = (rightW - gap * 2) / 3;
    const int row2Y = g.gridY + 2 * (sq + gap);
    for (int col = 0; col < 3; ++col) {
      const size_t si = static_cast<size_t>(kRightBotIdx[col]);
      if (si >= slots.size()) continue;
      const auto& slot = slots[si];
      const int cx = rightX + col * (col3W + gap);
      const int cw = (col == 2) ? (rightX + rightW - cx) : col3W;
      drawChipButton(cx, row2Y, cw, sq, slot.label, immediateMove, NeuStyle::FONT_SMALL);
      RectHit hit = makeGridHitRect(cx, row2Y, cw, sq, 2, col, 3, 3, gap, g.deckY, screenW, screenH);
      if (col == 0) {
        const int x1 = hit.x + hit.w;
        hit.x = splitMidX;
        hit.w = std::max(1, x1 - hit.x);
      }
      _sheetHits.push_back(ChipHit{hit, "move", slot.label, slot.command});
    }
    return;
  }

  if (_activeTab == SheetTab::Actions) {
    const auto& lex = _session.lexicon();
    std::vector<std::string> allVerbs = lex.coreActions();
    for (const auto& v : lex.extraActions()) allVerbs.push_back(v);

    const int cols = 4, rows = 4;
    const int cellW = (totalW - gap * (cols - 1)) / cols;
    const int cellH = std::max(36, (g.gridH - gap * (rows - 1)) / rows);
    const int perPage = 12;
    int numPages = std::max(1, static_cast<int>((allVerbs.size() + perPage - 1) / perPage));
    if (_actionsPage >= numPages) _actionsPage = 0;

    size_t startIdx = static_cast<size_t>(_actionsPage * perPage);
    for (int i = 0; i < perPage && startIdx + static_cast<size_t>(i) < allVerbs.size(); ++i) {
      int row = i / cols, col = i % cols;
      int cx = gx + col * (cellW + gap);
      int cw = (col == cols - 1) ? (gx + totalW - cx) : cellW;
      int cy = g.gridY + row * (cellH + gap);
      const std::string& verb = allVerbs[startIdx + static_cast<size_t>(i)];
      drawChipButton(cx, cy, cw, cellH, verb, false, NeuStyle::FONT_SMALL);
      _sheetHits.push_back(ChipHit{
          makeGridHitRect(cx, cy, cw, cellH, row, col, rows, cols, gap, g.deckY, screenW, screenH),
          "verb", verb, verb});
    }

    const auto& preps = lex.prepositions();
    int prepSlots = (numPages > 1) ? 3 : 4;
    size_t prepPageCount = (prepSlots > 0 && !preps.empty())
                               ? (preps.size() + static_cast<size_t>(prepSlots) - 1) /
                                     static_cast<size_t>(prepSlots)
                               : 1;
    size_t prepStart =
        (numPages > 1) ? (static_cast<size_t>(_actionsPage) % prepPageCount) *
                             static_cast<size_t>(prepSlots)
                       : 0;
    int rowY = g.gridY + 3 * (cellH + gap);
    for (int col = 0; col < prepSlots && prepStart + static_cast<size_t>(col) < preps.size(); ++col) {
      int cx = gx + col * (cellW + gap);
      int cw = (col == cols - 1) ? (gx + totalW - cx) : cellW;
      const std::string& pStr = preps[prepStart + static_cast<size_t>(col)];
      drawChipButton(cx, rowY, cw, cellH, pStr, false, NeuStyle::FONT_SMALL);
      _sheetHits.push_back(ChipHit{
          makeGridHitRect(cx, rowY, cw, cellH, 3, col, rows, cols, gap, g.deckY, screenW, screenH),
          "prep", pStr, pStr});
    }
    if (numPages > 1) {
      int cx = gx + 3 * (cellW + gap);
      int cw = gx + totalW - cx;
      drawPagerButton(cx, rowY, cw, cellH, _actionsPage + 1, numPages);
      _sheetHits.push_back(ChipHit{
          makeGridHitRect(cx, rowY, cw, cellH, 3, 3, rows, cols, gap, g.deckY, screenW, screenH),
          "more_act", "", ""});
    }
    return;
  }

  if (_activeTab == SheetTab::Words) {
    const auto& lex = _session.lexicon();
    const auto& vm = _session.vm();
    std::vector<std::string> words = lex.rankedWordsForPalette(vm, _session.commandBuffer());
    for (const char* u : {"all", "it"}) {
      if (lex.isDictionaryWord(vm, u) &&
          std::find(words.begin(), words.end(), u) == words.end()) {
        words.emplace_back(u);
      }
    }

    const int cols = 3, rows = 4;
    const int cellW = (totalW - gap * (cols - 1)) / cols;
    const int cellH = std::max(36, (g.gridH - gap * (rows - 1)) / rows);
    bool paged = words.size() > 12;
    int slotCount = paged ? 11 : 12;
    int numPages = std::max(1, static_cast<int>((words.size() + slotCount - 1) / slotCount));
    if (_wordsPage >= numPages) _wordsPage = 0;

    size_t startIdx = static_cast<size_t>(_wordsPage * slotCount);
    for (int i = 0; i < slotCount && startIdx + static_cast<size_t>(i) < words.size(); ++i) {
      int row = i / cols, col = i % cols;
      int cx = gx + col * (cellW + gap);
      int cw = (col == cols - 1) ? (gx + totalW - cx) : cellW;
      int cy = g.gridY + row * (cellH + gap);
      const std::string& wStr = words[startIdx + static_cast<size_t>(i)];
      drawChipButton(cx, cy, cw, cellH, wStr, false, NeuStyle::FONT_SMALL);
      _sheetHits.push_back(ChipHit{
          makeGridHitRect(cx, cy, cw, cellH, row, col, rows, cols, gap, g.deckY, screenW, screenH),
          "word", wStr, wStr});
    }
    if (paged) {
      int cx = gx + 2 * (cellW + gap);
      int cw = gx + totalW - cx;
      int cy = g.gridY + 3 * (cellH + gap);
      drawPagerButton(cx, cy, cw, cellH, _wordsPage + 1, numPages);
      _sheetHits.push_back(ChipHit{
          makeGridHitRect(cx, cy, cw, cellH, 3, 2, rows, cols, gap, g.deckY, screenW, screenH),
          "more_words", "", ""});
    }
    return;
  }

  // SheetTab::History
  const auto hist = _session.lexicon().rankedHistoryForRoom(8);
  const int cols = 2, rows = 4;
  const int cellW = (totalW - gap) / cols;
  const int cellH = std::max(36, (g.gridH - gap * (rows - 1)) / rows);
  for (int i = 0; i < 8 && static_cast<size_t>(i) < hist.size(); ++i) {
    int row = i / cols, col = i % cols;
    int cx = gx + col * (cellW + gap);
    int cw = (col == cols - 1) ? (gx + totalW - cx) : cellW;
    int cy = g.gridY + row * (cellH + gap);
    const std::string& hCmd = hist[static_cast<size_t>(i)];
    drawChipButton(cx, cy, cw, cellH, hCmd, true, NeuStyle::FONT_SMALL);
    _sheetHits.push_back(ChipHit{
        makeGridHitRect(cx, cy, cw, cellH, row, col, rows, cols, gap, g.deckY, screenW, screenH),
        "hist", hCmd, hCmd});
  }
}

void ZMachineEngine::drawSheet(const SheetGeometry& g) {
  auto* r = _display.getRenderer();
  if (!r) return;
  const int w = _display.getWidth();
  const int h = _display.getHeight();
  _cmdBarHits.clear();
  _sheetHits.clear();

  r->fillRect(0, g.sheetY, w, h - g.sheetY, true);

  if (_session.vm().status() == eenk::ZStepStatus::NeedCharInput) {
    drawTextAligned(*r, NeuStyle::FONT_SMALL, g.deckX + 8, g.tabBarY, g.deckW - 16, g.tabBarH,
                    I18n::tr(StrId::Z_CHAR_PROMPT), false, EpdFontFamily::BOLD, 1);
    drawPaletteGrid(g);
    return;
  }

  drawCommandAndAutoStrip(g);
  drawTabBar(g);
  drawPaletteGrid(g);
}

void ZMachineEngine::renderFull(bool forceFullRefresh) {
  rebuildTranscriptLayout();
  scrollToTurnStart(_lastTurnFirstLine);
  SheetGeometry g = computeGeometry();

  _display.clear();
  drawTopBar(g);
  drawUpperWindow(g);
  drawTranscript(g);
  drawSheet(g);

  ++_refreshCount;
  if (forceFullRefresh ||
      (_settings.refreshInterval > 0 && (_refreshCount % _settings.refreshInterval) == 0)) {
    _display.fullRefresh();
  } else {
    _display.present();
  }
}

// ── FreeInkUI Touch On-Screen Keyboard Modal ─────────────────────────────────

void ZMachineEngine::renderKeyboardOverlay(const std::string& draft, bool shifted, bool symbols) {
  auto* r = _display.getRenderer();
  if (!r) return;

  const int w = _display.getWidth();
  const int h = _display.getHeight();
  const int kbH = 264;
  const int barH = 48;
  const int panelY = h - kbH - barH - 8;

  // Crisp black top border & white input preview bar above the FreeInkUI keyboard
  r->fillRect(0, panelY, w, h - panelY, true);
  const int pad = 8;
  const int closeW = 42;
  const int fieldW = w - pad * 3 - closeW;
  r->fillRect(pad, panelY + 6, fieldW, barH - 8, false);
  const std::string preview = draft.empty()
                                  ? std::string(I18n::tr(StrId::Z_KB_PROMPT))
                                  : ("> " + draft + "_");
  if (draft.empty()) r->setHalftone(true);
  drawTextAligned(*r, NeuStyle::FONT_BODY, pad + 10, panelY + 6, fieldW - 20, barH - 8, preview,
                  true, draft.empty() ? EpdFontFamily::REGULAR : EpdFontFamily::BOLD, 0);
  if (draft.empty()) r->setHalftone(false);

  // Close/Cancel button ("X")
  const int closeX = w - pad - closeW;
  r->fillRect(closeX, panelY + 6, closeW, barH - 8, false);
  drawTextAligned(*r, NeuStyle::FONT_BODY, closeX, panelY + 6, closeW, barH - 8, "X", true,
                  EpdFontFamily::BOLD, 1);

  // Solid black deck behind FreeInkUI white keycaps (matches Option C1c deck!)
  const int kbY = panelY + barH + 2;
  r->fillRect(0, kbY, w, h - kbY, true);

  EenkGfxDrawTarget target(*r);
  freeink::ui::InteractionBuffer<64> hits;
  freeink::ui::DeviceContext dev{};
  dev.width = static_cast<int16_t>(w);
  dev.height = static_cast<int16_t>(h);
  dev.hasTouch = true;
  dev.hasButtons = true;
  freeink::ui::InputSnapshot emptyInput{};
  freeink::ui::Frame<64> frame(target, dev, emptyInput, hits);

  freeink::ui::QwertyKeyboardProps props;
  props.layout = pickKeyboardLayout(_session.lexicon().language());
  props.shifted = shifted;
  props.symbols = symbols;
  props.keyAction = 100;
  props.shiftAction = 101;
  props.modeAction = 102;
  props.deleteAction = 103;
  props.okAction = 104;
  props.okLabel = I18n::tr(StrId::Z_KB_OK);
  props.padding = freeink::ui::Insets{6, 6, 8, 6};
  props.rowGap = 6;
  props.gap = 4;
  props.keyRadius = 0;  // Neubrutalist sharp white tiles on black deck
  props.keyStyles.explicitlySet = true;
  props.keyStyles.normal.background = freeink::ui::Paint::solid(freeink::ui::Color::White);
  props.keyStyles.normal.foreground = freeink::ui::Paint::solid(freeink::ui::Color::Black);
  props.keyStyles.selected.background = freeink::ui::Paint::solid(freeink::ui::Color::Black);
  props.keyStyles.selected.foreground = freeink::ui::Paint::solid(freeink::ui::Color::White);
  props.keyStyles.selected.border = freeink::ui::Paint::solid(freeink::ui::Color::White);
  props.keyStyles.selected.borderWidth = 2;
  props.keyStyles.active = props.keyStyles.selected;
  props.keyStyles.focused = props.keyStyles.normal;
  props.keyStyles.disabled = props.keyStyles.normal;
  freeink::ui::qwertyKeyboard(frame,
                              freeink::ui::Rect{0, static_cast<int16_t>(kbY),
                                                static_cast<int16_t>(w),
                                                static_cast<int16_t>(h - kbY)},
                              props);
}

std::string ZMachineEngine::runFreeInkKeyboardModal() {
  auto* r = _display.getRenderer();
  if (!r) return {};

  const int w = _display.getWidth();
  const int h = _display.getHeight();
  const int kbH = 264;
  const int barH = 48;
  const int panelY = h - kbH - barH - 8;
  const int kbY = panelY + barH + 2;
  const int closeW = 42;
  const int closeX = w - 8 - closeW;
  const RectHit closeHit{closeX - 4, panelY, closeW + 12, barH + 4};

  std::string draft;
  bool shifted = false;
  bool symbols = false;
  const auto layoutId = pickKeyboardLayout(_session.lexicon().language());

  freeink::ui::InteractionBuffer<64> hits;
  auto redrawKb = [&]() {
    renderKeyboardOverlay(draft, shifted, symbols);
    hits.clear();
    EenkGfxDrawTarget target(*r);
    freeink::ui::DeviceContext dev{};
    dev.width = static_cast<int16_t>(w);
    dev.height = static_cast<int16_t>(h);
    dev.hasTouch = true;
    dev.hasButtons = true;
    freeink::ui::InputSnapshot emptyInput{};
    freeink::ui::Frame<64> frame(target, dev, emptyInput, hits);
    freeink::ui::QwertyKeyboardProps props;
    props.layout = layoutId;
    props.shifted = shifted;
    props.symbols = symbols;
    props.keyAction = 100;
    props.shiftAction = 101;
    props.modeAction = 102;
    props.deleteAction = 103;
    props.okAction = 104;
    props.okLabel = I18n::tr(StrId::Z_KB_OK);
    props.padding = freeink::ui::Insets{6, 6, 8, 6};
    props.rowGap = 6;
    props.gap = 4;
    props.keyRadius = 0;
    props.keyStyles.explicitlySet = true;
    props.keyStyles.normal.background = freeink::ui::Paint::solid(freeink::ui::Color::White);
    props.keyStyles.normal.foreground = freeink::ui::Paint::solid(freeink::ui::Color::Black);
    props.keyStyles.selected.background = freeink::ui::Paint::solid(freeink::ui::Color::Black);
    props.keyStyles.selected.foreground = freeink::ui::Paint::solid(freeink::ui::Color::White);
    props.keyStyles.selected.border = freeink::ui::Paint::solid(freeink::ui::Color::White);
    props.keyStyles.selected.borderWidth = 2;
    props.keyStyles.active = props.keyStyles.selected;
    props.keyStyles.focused = props.keyStyles.normal;
    props.keyStyles.disabled = props.keyStyles.normal;
    freeink::ui::qwertyKeyboard(frame,
                                freeink::ui::Rect{0, static_cast<int16_t>(kbY),
                                                  static_cast<int16_t>(w),
                                                  static_cast<int16_t>(h - kbY)},
                                props);
    _display.present();
  };

  redrawKb();

  for (;;) {
    ButtonEvent ev = _input.pollInput();
    if (ev == ButtonEvent::SLEEP) {
      _shouldSleep = true;
      return {};
    }
    if (ev == ButtonEvent::BACK || ev == ButtonEvent::QUIT) {
      return {};
    }
    if (ev == ButtonEvent::CONFIRM) {
      return trimCopy(draft);
    }

    int tx = -1, ty = -1;
    if (_input.getTouchPosition(tx, ty) && tx >= 0 && ty >= 0) {
      if (closeHit.contains(tx, ty) || ty < panelY) {
        return {};
      }
      freeink::ui::InputSnapshot snap{};
      snap.touchReleased = true;
      snap.touchX = static_cast<int16_t>(tx);
      snap.touchY = static_cast<int16_t>(ty);
      const auto act = hits.route(snap);
      if (act.action == 104) {
        return trimCopy(draft);  // OK inserts into command box WITHOUT submitting!
      } else if (act.action == 101) {
        shifted = !shifted;
        redrawKb();
      } else if (act.action == 102) {
        symbols = !symbols;
        shifted = false;
        redrawKb();
      } else if (act.action == 103) {
        popLastUtf8Codepoint(draft);
        redrawKb();
      } else if (act.action == 100) {
        const auto& layout = freeink::ui::builtinKeyboardLayout(layoutId, shifted, symbols, false, false);
        const auto kAct = freeink::ui::keyboardActivationFor(layout, act.value, false);
        if (kAct.kind == freeink::ui::KeyboardActivationKind::Text && kAct.text && draft.size() < 96) {
          draft += kAct.text;
          if (shifted) shifted = false;
          redrawKb();
        }
      }
    }
#ifdef PLATFORM_ESP32
    delay(10);
#else
    SDL_Delay(16);
#endif
  }
}

// ── Story Menu ───────────────────────────────────────────────────────────────

bool ZMachineEngine::runStoryMenu() {
  enum class Act { Resume, Undo, Restart, ExitToLibrary };
  std::vector<std::string> items;
  std::vector<Act> acts;

  items.emplace_back(I18n::tr(StrId::BOOK_RESUME));
  acts.push_back(Act::Resume);

  if (_session.vm().canAutoUndo()) {
    items.emplace_back(I18n::tr(StrId::Z_MENU_UNDO));
    acts.push_back(Act::Undo);
  }

  items.emplace_back(I18n::tr(StrId::STORY_MENU_RESTART));
  acts.push_back(Act::Restart);

  items.emplace_back(I18n::tr(StrId::STORY_MENU_SAVE_EXIT));
  acts.push_back(Act::ExitToLibrary);

  std::string hdr = _session.storyTitle().empty() ? std::string("eenk") : _session.storyTitle();
  auto sl = _session.vm().getStatusLine();
  if (sl.valid) {
    char metaBuf[64];
    if (sl.isTimeGame) {
      std::snprintf(metaBuf, sizeof(metaBuf), " · %02d:%02d",
                    static_cast<int>(sl.scoreOrHours), static_cast<int>(sl.movesOrMins));
    } else {
      std::snprintf(metaBuf, sizeof(metaBuf), " · ");
      const size_t baseLen = std::strlen(metaBuf);
      std::snprintf(metaBuf + baseLen, sizeof(metaBuf) - baseLen,
                    I18n::tr(StrId::Z_MENU_SCORE_TURNS_FMT),
                    static_cast<int>(sl.scoreOrHours), static_cast<int>(sl.movesOrMins));
    }
    hdr += metaBuf;
  }

  int pick = MenuModalWidget::show(_display, _input, _batteryWidget,
                                   I18n::tr(StrId::STORY_MENU_TITLE), items, 0, hdr.c_str());
  if (pick < 0 || static_cast<size_t>(pick) >= acts.size()) {
    return false;
  }

  switch (acts[static_cast<size_t>(pick)]) {
    case Act::Resume:
      return false;

    case Act::Undo:
      if (_session.performUndo(I18n::tr(StrId::Z_NOTE_UNDID))) {
        _dirtySave = true;
        saveProgress();
      }
      return false;

    case Act::Restart:
      if (ModalDialogWidget::show(_display, _input, _batteryWidget,
                                  I18n::tr(StrId::CONFIRM_RESTART_TITLE),
                                  I18n::tr(StrId::CONFIRM_RESTART_MSG), hdr.c_str())) {
        if (!_savePath.empty()) {
          _storage.deleteFile(_savePath.c_str());
        }
        _wrapCache.clear();
        _session.restart();
        _dirtySave = false;
      }
      return false;

    case Act::ExitToLibrary:
      saveProgress();
      _done = true;
      return true;
  }
  return false;
}

// ── Tap Handling & Main Update Tick ──────────────────────────────────────────

void ZMachineEngine::handleTap(int tx, int ty) {
  if (_backBtnRect.contains(tx, ty)) {
    saveProgress();
    _done = true;
    return;
  }
  if (_menuBtnRect.contains(tx, ty)) {
    if (!runStoryMenu()) {
      renderFull(false);
    }
    return;
  }
  if (_scrollUpRect.contains(tx, ty)) {
    SheetGeometry g = computeGeometry();
    int pageStep = std::max(40, (g.vpBot - g.vpTop) - narrativeLineHeight());
    int nextY = std::max(0, _scrollY - pageStep);
    if (nextY != _scrollY) {
      _scrollY = nextY;
      drawTranscript(g);
      _display.present();
    }
    return;
  }
  if (_scrollDownRect.contains(tx, ty)) {
    SheetGeometry g = computeGeometry();
    int vpH = std::max(1, g.vpBot - g.vpTop);
    int pageStep = std::max(40, vpH - narrativeLineHeight());
    int maxS = std::max(0, _totalContentH - vpH);
    int nextY = std::min(maxS, _scrollY + pageStep);
    if (nextY != _scrollY) {
      _scrollY = nextY;
      drawTranscript(g);
      _display.present();
    }
    return;
  }

  // Command bar & Smart Strip pills
  for (const auto& ch : _cmdBarHits) {
    if (!ch.rect.contains(tx, ty)) continue;
    if (ch.role == "send") {
      if (!trimCopy(_session.commandBuffer()).empty()) {
        executeCommand(_session.commandBuffer());
      }
    } else if (ch.role == "bs") {
      if (!_session.commandBuffer().empty()) {
        _session.backspaceToken();
        SheetGeometry g = computeGeometry();
        drawSheet(g);
        _display.present();
      }
    } else if (ch.role == "kb") {
      std::string entered = runFreeInkKeyboardModal();
      if (_shouldSleep) return;
      if (!entered.empty()) {
        _session.appendToken(entered);
      }
      renderFull(false);
    } else if (ch.role == "auto") {
      _session.replaceLastToken(ch.value);
      SheetGeometry g = computeGeometry();
      drawSheet(g);
      _display.present();
    } else if (ch.role == "smart") {
      const auto& lex = _session.lexicon();
      if (_session.commandBuffer().empty() &&
          (ch.value == lex.yesWord() || ch.value == lex.noWord())) {
        executeCommand(ch.value);
      } else {
        _session.appendToken(ch.value);
        SheetGeometry g = computeGeometry();
        drawSheet(g);
        _display.present();
      }
    }
    return;
  }

  // Tab bar & palette grid
  for (const auto& ch : _sheetHits) {
    if (!ch.rect.contains(tx, ty)) continue;
    if (ch.role == "tab") {
      SheetTab next = _activeTab;
      if (ch.value == "move") next = SheetTab::Move;
      else if (ch.value == "actions") next = SheetTab::Actions;
      else if (ch.value == "words") next = SheetTab::Words;
      else if (ch.value == "history") next = SheetTab::History;
      if (next != _activeTab) {
        _activeTab = next;
        SheetGeometry g = computeGeometry();
        drawSheet(g);
        _display.present();
      }
    } else if (ch.role == "key") {
      uint8_t k = ch.value.empty() ? 13 : static_cast<uint8_t>(ch.value[0]);
      executeSingleChar(k);
    } else if (ch.role == "move") {
      if (_session.commandBuffer().empty()) {
        executeCommand(ch.value);
      } else {
        _session.appendToken(ch.value);
        SheetGeometry g = computeGeometry();
        drawSheet(g);
        _display.present();
      }
    } else if (ch.role == "hist") {
      executeCommand(ch.value);
    } else if (ch.role == "verb" || ch.role == "prep" || ch.role == "word") {
      _session.appendToken(ch.value);
      SheetGeometry g = computeGeometry();
      drawSheet(g);
      _display.present();
    } else if (ch.role == "more_act") {
      ++_actionsPage;
      SheetGeometry g = computeGeometry();
      drawSheet(g);
      _display.present();
    } else if (ch.role == "more_words") {
      ++_wordsPage;
      SheetGeometry g = computeGeometry();
      drawSheet(g);
      _display.present();
    }
    return;
  }

  // Tappable words directly inside the narrative prose
  for (const auto& pw : _proseHits) {
    if (pw.rect.contains(tx, ty)) {
      _session.appendToken(pw.word);
      SheetGeometry g = computeGeometry();
      drawSheet(g);
      _display.present();
      return;
    }
  }
}

void ZMachineEngine::update() {
  if (_done || _shouldSleep) return;

  ButtonEvent ev = _input.pollInput();
  int tx = -1, ty = -1;
  if (_input.getTouchPosition(tx, ty) && tx >= 0 && ty >= 0) {
    handleTap(tx, ty);
    return;
  }

  if (ev == ButtonEvent::SLEEP) {
    saveProgress();
    _shouldSleep = true;
    return;
  }
  if (ev == ButtonEvent::QUIT || ev == ButtonEvent::BACK) {
    if (!runStoryMenu()) {
      renderFull(false);
    }
    return;
  }
  if (ev == ButtonEvent::TOP_EDGE_SWIPE && _batteryWidget) {
    QuickMenuWidget qm(_display, _input, *_batteryWidget, _frontlight, _settings);
    QuickMenuAction act = qm.show();
    if (act == QuickMenuAction::SLEEP_DEVICE) {
      saveProgress();
      _shouldSleep = true;
    } else {
      renderFull(false);
    }
    return;
  }
  if (ev == ButtonEvent::CONFIRM && _session.vm().status() == eenk::ZStepStatus::NeedCharInput) {
    executeSingleChar('\r');
    return;
  }
  if (ev == ButtonEvent::UP || ev == ButtonEvent::SWIPE_DOWN) {
    SheetGeometry g = computeGeometry();
    int pageStep = std::max(40, (g.vpBot - g.vpTop) - narrativeLineHeight());
    int nextY = std::max(0, _scrollY - pageStep);
    if (nextY != _scrollY) {
      _scrollY = nextY;
      drawTranscript(g);
      _display.present();
    }
    return;
  }
  if (ev == ButtonEvent::DOWN || ev == ButtonEvent::SWIPE_UP) {
    SheetGeometry g = computeGeometry();
    int vpH = std::max(1, g.vpBot - g.vpTop);
    int pageStep = std::max(40, vpH - narrativeLineHeight());
    int maxS = std::max(0, _totalContentH - vpH);
    int nextY = std::min(maxS, _scrollY + pageStep);
    if (nextY != _scrollY) {
      _scrollY = nextY;
      drawTranscript(g);
      _display.present();
    }
    return;
  }
  if ((ev == ButtonEvent::SWIPE_LEFT || ev == ButtonEvent::SWIPE_RIGHT ||
       ev == ButtonEvent::LEFT || ev == ButtonEvent::RIGHT) &&
      _session.vm().status() != eenk::ZStepStatus::NeedCharInput) {
    int cur = static_cast<int>(_activeTab);
    bool forward = (ev == ButtonEvent::SWIPE_LEFT || ev == ButtonEvent::RIGHT);
    cur = forward ? ((cur + 1) % 4) : ((cur + 3) % 4);
    _activeTab = static_cast<SheetTab>(cur);
    SheetGeometry g = computeGeometry();
    drawSheet(g);
    _display.present();
    return;
  }

#ifdef PLATFORM_ESP32
  delay(10);
#else
  SDL_Delay(16);
#endif
}

#endif  // EENK_ENABLE_ZCODE
