#include "InkDisplayManager.h"
#include "InkRichTextParser.h"
#include "InkStoryManager.h"
#include "ui/ImageWidget.h"
#include <algorithm>
#include <cstdio>
#include <BuiltinFonts.h>
#include <EpdFont.h>
#include <EpdFontFamily.h>
#include <GfxRenderer.h>
#include <StreamingEpdFont.h>
#include <StreamingEpdFontFamily.h>
#include <choice.h>

static constexpr int FONT_NARRATIVE = 1;
static constexpr int FONT_CHOICE = 2;

// Builtin fonts
#include <builtinFonts/reader_2b.h>
#include <builtinFonts/reader_bold_2b.h>
#include <builtinFonts/reader_italic_2b.h>
#include <builtinFonts/reader_medium_2b.h>
#include <builtinFonts/reader_medium_bold_2b.h>
#include <builtinFonts/reader_medium_italic_2b.h>
#include <builtinFonts/literata_medium_2b.h>
#include <builtinFonts/literata_medium_bold_2b.h>
#include <builtinFonts/literata_medium_italic_2b.h>
#include <builtinFonts/literata_small_2b.h>
#include <builtinFonts/literata_small_bold_2b.h>
#include <builtinFonts/literata_small_italic_2b.h>
#include <builtinFonts/ui_10.h>
#include <builtinFonts/ui_12.h>
#include <builtinFonts/ui_bold_10.h>
#include <builtinFonts/ui_bold_12.h>

extern const BuiltinFontEntry kBuiltinFonts[] = {
    {"sans-medium", "Sans M", &reader_medium_2b, &reader_medium_bold_2b,
     &reader_medium_italic_2b, nullptr},
    {"sans-small", "Sans S", &reader_2b, &reader_bold_2b, &reader_italic_2b,
     nullptr},
    {"serif-medium", "Serif M", &literata_medium_2b, &literata_medium_bold_2b,
     &literata_medium_italic_2b, nullptr},
    {"serif-small", "Serif S", &literata_small_2b, &literata_small_bold_2b,
     &literata_small_italic_2b, nullptr},
    {"sans", "Sans", &reader_medium_2b, &reader_medium_bold_2b,
     &reader_medium_italic_2b, nullptr},
    {"serif", "Serif", &literata_medium_2b, &literata_medium_bold_2b,
     &literata_medium_italic_2b, nullptr},
};

extern const size_t kBuiltinFontCount =
    sizeof(kBuiltinFonts) / sizeof(kBuiltinFonts[0]);

struct ChoiceFontEntry {
  const EpdFontData *regular;
  const EpdFontData *bold;
};

static const ChoiceFontEntry kChoiceFontEntries[] = {
    {&ui_10, &ui_bold_10},
    {&ui_12, &ui_bold_12},
};
static constexpr int kChoiceFontCount =
    static_cast<int>(sizeof(kChoiceFontEntries) / sizeof(kChoiceFontEntries[0]));

int WrappedLine::getHeight(GfxRenderer *renderer) const {
  if (!renderer)
    return 0;
  int h = isImage ? imageHeight : renderer->getLineHeight(FONT_NARRATIVE);
  if (endOfParagraph) {
    h += (renderer->getLineHeight(FONT_NARRATIVE) / 2);
  }
  return h;
}

InkDisplayManager::InkDisplayManager(IDisplay &display) : _display(display) {}

InkDisplayManager::~InkDisplayManager() {
  if (_streamingFamily) {
    delete _streamingFamily;
    _streamingFamily = nullptr;
  }
}

void InkDisplayManager::applySettings(const AppSettings &settings) {
  _settings = settings;
  GfxRenderer *renderer = _display.getRenderer();
  if (renderer) {
    int idx = settings.choiceFontIndex;
    if (idx < 0 || idx >= kChoiceFontCount)
      idx = 1; // default ui_12
    static EpdFont choiceReg(kChoiceFontEntries[idx].regular);
    static EpdFont choiceBold(kChoiceFontEntries[idx].bold);
    static EpdFontFamily choiceFamily(&choiceReg, &choiceBold);
    choiceReg = EpdFont(kChoiceFontEntries[idx].regular);
    choiceBold = EpdFont(kChoiceFontEntries[idx].bold);
    choiceFamily = EpdFontFamily(&choiceReg, &choiceBold);
    renderer->insertFont(FONT_CHOICE, choiceFamily);
  }
  // Never clear _wrappedLines (keep existing story history accessible);
  // only refresh choice wrapping, invalidate cached pixel page history,
  // and recompute scroll bounds for the new font/margin metrics.
  rewrapChoices();
  clearPageHistory();
  updateMaxScrollY();
}

void InkDisplayManager::rewrapChoices() {
  if (_choiceText.empty()) {
    return;
  }
  GfxRenderer *renderer = _display.getRenderer();
  int narrativeWidth = 0;
  if (renderer) {
    int width = _display.getWidth();
    int marginX = _settings.marginPx;
    narrativeWidth = width - (2 * marginX);
  }
  _wrappedChoices.clear();
  for (const auto &text : _choiceText) {
    std::vector<TextBlock> wrapped;
    if (renderer && narrativeWidth > 24) {
      int indicatorWidth = 24;
      std::vector<TextRun> runs = InkRichTextParser::parse(text.c_str());
      wrapped = renderer->wrapRichText(
          FONT_CHOICE, runs, narrativeWidth - indicatorWidth, 100);
      if (wrapped.empty()) {
        TextBlock empty;
        empty.addRun("", EpdFontFamily::REGULAR);
        wrapped.push_back(empty);
      }
    }
    _wrappedChoices.push_back(std::move(wrapped));
  }
}

static void buildFamilyFromEntry(const BuiltinFontEntry *e, EpdFont &r,
                                 EpdFont &b, EpdFont &it, EpdFont &bi,
                                 EpdFontFamily &family) {
  const EpdFontData *reg = e->regular;
  r = EpdFont(reg);
  b = EpdFont(e->bold ? e->bold : reg);
  it = EpdFont(e->italic ? e->italic : reg);
  bi = EpdFont(e->boldItalic ? e->boldItalic : (e->bold ? e->bold : reg));
  family = EpdFontFamily(&r, &b, &it, &bi);
}

void InkDisplayManager::resolveAndApplyFont(const StoryMetadata &meta,
                                            const char *storyBase,
                                            const char *storyDir) {
  if (_streamingFamily) {
    delete _streamingFamily;
    _streamingFamily = nullptr;
  }
  GfxRenderer *renderer = _display.getRenderer();
  static EpdFont s_r(&reader_medium_2b), s_b(&reader_medium_2b),
      s_it(&reader_medium_2b), s_bi(&reader_medium_2b);
  static EpdFontFamily s_narrFamily(&s_r, &s_b, &s_it, &s_bi);

  auto applyBuiltin = [&](size_t index) {
    const BuiltinFontEntry *e = getBuiltinByIndex(index);
    buildFamilyFromEntry(e, s_r, s_b, s_it, s_bi, s_narrFamily);
    if (renderer) {
      renderer->removeStreamingFont(FONT_NARRATIVE);
      renderer->insertFont(FONT_NARRATIVE, s_narrFamily);
    }
    printf("[InkEngine] Font: builtin '%s'\n", e->token);
  };

  char sidecarDir1[512] = {};
  char sidecarDir2[512] = {};
  if (storyDir && storyDir[0]) {
    snprintf(sidecarDir1, sizeof(sidecarDir1), "%s", storyDir);
  }
  if (storyBase && storyBase[0]) {
#ifdef PLATFORM_NATIVE
    snprintf(sidecarDir2, sizeof(sidecarDir2), "stories/%s", storyBase);
#else
    snprintf(sidecarDir2, sizeof(sidecarDir2), "/stories/%s", storyBase);
#endif
  }

  const char *dirs[4];
  int ndirs = 0;
  if (sidecarDir1[0])
    dirs[ndirs++] = sidecarDir1;
  if (sidecarDir2[0] && strcmp(sidecarDir2, sidecarDir1) != 0)
    dirs[ndirs++] = sidecarDir2;
  dirs[ndirs++] = "/fonts";
  dirs[ndirs] = nullptr;

  auto applySdFont = [&](const char *stemName) {
    if (_streamingFamily) {
      delete _streamingFamily;
      _streamingFamily = nullptr;
    }
    _streamingFamily = new StreamingEpdFontFamily();
    if (_streamingFamily->load(stemName, dirs)) {
      if (renderer) {
        static EpdFont s_sdR(&ui_12), s_sdB(&ui_12), s_sdI(&ui_12),
            s_sdBI(&ui_12);
        static EpdFontFamily s_sdFamily(&s_sdR);
        s_sdR = EpdFont(_streamingFamily->getData(EpdFontFamily::REGULAR));
        s_sdB = EpdFont(_streamingFamily->getData(EpdFontFamily::BOLD));
        s_sdI = EpdFont(_streamingFamily->getData(EpdFontFamily::ITALIC));
        s_sdBI = EpdFont(_streamingFamily->getData(EpdFontFamily::BOLD_ITALIC));
        s_sdFamily = EpdFontFamily(&s_sdR, &s_sdB, &s_sdI, &s_sdBI);
        renderer->insertFont(FONT_NARRATIVE, s_sdFamily);
        renderer->removeStreamingFont(FONT_NARRATIVE);
        for (int i = 0; i < 4; ++i) {
          auto st = static_cast<EpdFontFamily::Style>(i);
          if (_streamingFamily->slot(st)) {
            renderer->setStreamingFont(FONT_NARRATIVE, st,
                                       _streamingFamily->slot(st));
          }
        }
      }
      printf("[InkEngine] Font: SD family '%s'\n", stemName);
      return true;
    }
    delete _streamingFamily;
    _streamingFamily = nullptr;
    return false;
  };

  auto applyUserSetting = [&]() {
    const char *fontName = _settings.storyFont;
    const BuiltinFontEntry *e = findBuiltinByToken(fontName);
    if (e) {
      applyBuiltin(e - kBuiltinFonts);
      return;
    }
    if (applySdFont(fontName)) {
      return;
    }
    printf("[InkEngine] Font: Setting '%s' failed, falling back to default\n",
           fontName);
    applyBuiltin(0);
  };

  if (_settings.overrideStoryFont || meta.fontNameLen == 0) {
    applyUserSetting();
    clearPageHistory();
    updateMaxScrollY();
    return;
  }

  char stem[16] = {};
  meta.getFontStem(stem, sizeof(stem));
  if (!stem[0]) {
    applyUserSetting();
    clearPageHistory();
    updateMaxScrollY();
    return;
  }

  const BuiltinFontEntry *e = findBuiltinByToken(stem);
  if (e) {
    applyBuiltin(e - kBuiltinFonts);
    clearPageHistory();
    updateMaxScrollY();
    return;
  }

  if (applySdFont(stem)) {
    clearPageHistory();
    updateMaxScrollY();
    return;
  }

  printf("[InkEngine] Font: SD family '%s' not found, falling back to user "
         "setting\n",
         stem);
  applyUserSetting();
  clearPageHistory();
  updateMaxScrollY();
}

void InkDisplayManager::clearHistory() {
  _wrappedLines.clear();
  clearPageHistory();
  _scrollY = 0;
  _maxScrollY = 0;
}

void InkDisplayManager::trimHistory(size_t targetLines, size_t hardMaxLines) {
  if (hardMaxLines == 0) {
    hardMaxLines = targetLines;
  }
  GfxRenderer *renderer = _display.getRenderer();
  auto popFrontAdjust = [&]() {
    if (renderer) {
      int h = _wrappedLines.front().getHeight(renderer);
      if (h > 0) {
        _scrollY = std::max(0, _scrollY - h);
        adjustPageHistory(-h);
      }
    }
    _wrappedLines.pop_front();
  };

  // Phase 1: Evict old history (from previous turns) down to targetLines
  while (_wrappedLines.size() > targetLines && !_wrappedLines.empty() && _wrappedLines.front().isOld) {
    popFrontAdjust();
  }

  // Phase 2: Failsafe eviction if history still exceeds hardMaxLines
  // (e.g. if the current turn alone is excessively long, evict oldest lines to prevent OOM)
  size_t phase2Evicted = 0;
  bool evictedCurrentTurn = false;
  while (_wrappedLines.size() > hardMaxLines && !_wrappedLines.empty()) {
    if (!_wrappedLines.front().isOld) {
      evictedCurrentTurn = true;
    }
    popFrontAdjust();
    phase2Evicted++;
  }
  if (evictedCurrentTurn) {
    printf("[InkDisplayManager] WARNING: trimmed %u current-turn line(s) "
           "(history %u > hardMax %u). Beginning of this turn is lost.\n",
           (unsigned)phase2Evicted,
           (unsigned)(_wrappedLines.size() + phase2Evicted),
           (unsigned)hardMaxLines);
  }
}

void InkDisplayManager::trimOldHistory(size_t targetLines) {
  // Phase 1 only: evict old (previous-turn) lines, never current-turn lines.
  GfxRenderer *renderer = _display.getRenderer();
  while (_wrappedLines.size() > targetLines && !_wrappedLines.empty() &&
         _wrappedLines.front().isOld) {
    if (renderer) {
      int h = _wrappedLines.front().getHeight(renderer);
      if (h > 0) {
        _scrollY = std::max(0, _scrollY - h);
        adjustPageHistory(-h);
      }
    }
    _wrappedLines.pop_front();
  }
}

void InkDisplayManager::trimScrolledAbove(size_t targetLines) {
  GfxRenderer *renderer = _display.getRenderer();
  if (!renderer) {
    return; // text-mode: no pixel viewport
  }
  bool evictedAny = false;
  while (_wrappedLines.size() > targetLines && !_wrappedLines.empty()) {
    int h = _wrappedLines.front().getHeight(renderer);
    if (h <= 0 || h > _scrollY) {
      break; // top line still (partially) visible or zero-height
    }
    _wrappedLines.pop_front();
    _scrollY -= h;
    _maxScrollY -= h;
    adjustPageHistory(-h);
    if (_maxScrollY < 0) {
      _maxScrollY = 0;
    }
    if (_scrollY < 0) {
      _scrollY = 0;
    }
    if (_scrollY > _maxScrollY) {
      _scrollY = _maxScrollY;
    }
    evictedAny = true;
  }
  if (evictedAny) {
    updateMaxScrollY();
  }
}

void InkDisplayManager::addWrappedLine(const WrappedLine &line) {
  _wrappedLines.push_back(line);
}

void InkDisplayManager::popOldestLine() {
  if (!_wrappedLines.empty()) {
    _wrappedLines.pop_front();
  }
}

void InkDisplayManager::markHistoryOld() {
  for (auto &line : _wrappedLines) {
    line.isOld = true;
  }
}

void InkDisplayManager::clearFontCache() {
  if (_streamingFamily) {
    _streamingFamily->clearCache();
  }
}

void InkDisplayManager::unloadStreamingFonts() {
  if (_streamingFamily) {
    // Remove streaming font pointers from renderer first
    GfxRenderer *renderer = _display.getRenderer();
    if (renderer) {
      renderer->removeStreamingFont(FONT_NARRATIVE);
    }
    // Fully destroy the family — frees _glyphs[], _intervals[], and
    // all StreamingEpdFont objects. This removes the ~30KB of glyph
    // table allocations that fragment the heap.
    delete _streamingFamily;
    _streamingFamily = nullptr;
  }
}

void InkDisplayManager::clearChoices() {
  _choiceText.clear();
  _choiceText.shrink_to_fit();
  _wrappedChoices.clear();
  _wrappedChoices.shrink_to_fit();
  _numChoices = 0;
  _selectedChoice = 0;
  _choicesRevealed = false;
}

void InkDisplayManager::collectChoices(ink::runtime::runner &runner) {
  clearChoices();

  GfxRenderer *renderer = _display.getRenderer();
  int narrativeWidth = 0;
  if (renderer) {
    int width = _display.getWidth();
    int marginX = _settings.marginPx;
    narrativeWidth = width - (2 * marginX);
  }

  for (const auto *c = runner->begin(); c != runner->end(); ++c) {
    const char *txt = c->text();
    std::string text = txt ? txt : "";
    _choiceText.push_back(text);

    std::vector<TextBlock> wrapped;
    if (renderer && narrativeWidth > 0) {
      int indicatorWidth = 24;
      std::vector<TextRun> runs = InkRichTextParser::parse(text.c_str());
      wrapped = renderer->wrapRichText(
          FONT_CHOICE, runs, narrativeWidth - indicatorWidth, 100);
      if (wrapped.empty()) {
        TextBlock empty;
        empty.addRun("", EpdFontFamily::REGULAR);
        wrapped.push_back(empty);
      }
    }
    _wrappedChoices.push_back(std::move(wrapped));
    ++_numChoices;
  }
}

void InkDisplayManager::setupStoryEndedChoices() {
  clearChoices();
  _numChoices = 1;
  _choiceText.push_back("The End");

  std::vector<TextBlock> wrapped;
  GfxRenderer *renderer = _display.getRenderer();
  if (renderer) {
    int width = _display.getWidth();
    int marginX = _settings.marginPx;
    int narrativeWidth = width - (2 * marginX);
    int indicatorWidth = 24;
    if (narrativeWidth > indicatorWidth) {
      int wrapWidth = narrativeWidth - indicatorWidth;
      wrapped = renderer->wrapRichText(
          FONT_CHOICE, {TextRun(_choiceText[0].c_str(), EpdFontFamily::Style::REGULAR)},
          wrapWidth, 2);
    }
  }
  _wrappedChoices.push_back(std::move(wrapped));
}

#ifdef PIO_UNIT_TESTING
void InkDisplayManager::setupTestChoices(const std::vector<std::string> &choices) {
  clearChoices();
  GfxRenderer *renderer = _display.getRenderer();
  int width = _display.getWidth();
  int marginX = _settings.marginPx;
  int narrativeWidth = width - (2 * marginX);
  int indicatorWidth = 24;

  for (size_t i = 0; i < choices.size(); ++i) {
    _choiceText.push_back(choices[i]);
    std::vector<TextBlock> wrapped;
    if (renderer && narrativeWidth > indicatorWidth) {
      int wrapWidth = narrativeWidth - indicatorWidth;
      std::vector<TextRun> runs = InkRichTextParser::parse(choices[i].c_str());
      wrapped = renderer->wrapRichText(FONT_CHOICE, runs, wrapWidth, 100);
      if (wrapped.empty()) {
        TextBlock empty;
        empty.addRun("", EpdFontFamily::REGULAR);
        wrapped.push_back(empty);
      }
    }
    _wrappedChoices.push_back(std::move(wrapped));
    ++_numChoices;
  }
  updateMaxScrollY();
}
#endif
InkDisplayManager::ChoiceLayout InkDisplayManager::getChoiceLayout(GfxRenderer *renderer) const {
  ChoiceLayout layout;
  layout.marginY = _settings.marginPx;
  layout.choiceLineHeight = renderer->getLineHeight(FONT_CHOICE);
  layout.choicePadding = layout.choiceLineHeight / 3;
  layout.minChoiceHeight = _settings.touchChoicesEnabled ? 64 : (layout.choiceLineHeight + 8);
  return layout;
}

int InkDisplayManager::getChoiceBlockHeight(const ChoiceLayout &l, int numLines) const {
  int textHeight = numLines * l.choiceLineHeight;
  return _settings.touchChoicesEnabled ? std::max(l.minChoiceHeight, textHeight) : (textHeight + 8);
}

int InkDisplayManager::getChoicesHeight() const {
  GfxRenderer *renderer = _display.getRenderer();
  if (!renderer || _numChoices == 0)
    return 0;

  int totalHeight = 0;
  ChoiceLayout l = getChoiceLayout(renderer);

  for (int i = 0; i < _numChoices; ++i) {
    int lines = std::max((size_t)1, _wrappedChoices[i].size());
    int choiceBlockHeight = getChoiceBlockHeight(l, lines);
    totalHeight += choiceBlockHeight;
  }

  return totalHeight + l.marginY + ((_numChoices - 1) * l.choicePadding);
}

int InkDisplayManager::getIndicatorHeight() const {
  GfxRenderer *renderer = _display.getRenderer();
  if (!renderer || _numChoices == 0)
    return 0;
  ChoiceLayout l = getChoiceLayout(renderer);
  int triSize = 12;
  int triHeight = (triSize + 1) / 2;
  return l.marginY + 2 + 4 + triHeight + l.marginY;
}

int InkDisplayManager::getAvailableHeight() const {
  int height = _display.getHeight();
  int marginY = _settings.marginPx;
  int avail = height - (2 * marginY);
  return avail > 0 ? avail : height;
}

int InkDisplayManager::getNarrativeHeight() const {
  GfxRenderer *renderer = _display.getRenderer();
  if (!renderer) {
    return 0;
  }
  int total = 0;
  for (const auto &w : _wrappedLines) {
    int h = w.getHeight(renderer);
    if (h > 0) {
      total += h;
    }
  }
  return total;
}

int InkDisplayManager::getOldLinesHeight() const {
  GfxRenderer *renderer = _display.getRenderer();
  if (!renderer) {
    return 0;
  }
  int total = 0;
  for (const auto &w : _wrappedLines) {
    if (!w.isOld) {
      break;
    }
    int h = w.getHeight(renderer);
    if (h > 0) {
      total += h;
    }
  }
  return total;
}

std::vector<int> InkDisplayManager::getLineStartOffsets() const {
  std::vector<int> offsets;
  offsets.reserve(_wrappedLines.size() + 1);
  offsets.push_back(0);
  GfxRenderer *renderer = _display.getRenderer();
  if (!renderer) {
    return offsets;
  }
  int acc = 0;
  for (const auto &w : _wrappedLines) {
    int h = w.getHeight(renderer);
    if (h < 0) {
      h = 0;
    }
    acc += h;
    offsets.push_back(acc);
  }
  return offsets;
}

int InkDisplayManager::snapDownToLine(int rawTarget) const {
  GfxRenderer *renderer = _display.getRenderer();
  if (!renderer) {
    return rawTarget;
  }
  std::vector<int> offsets = getLineStartOffsets();
  if (offsets.empty()) {
    return rawTarget;
  }
  int total = offsets.back();
  if (rawTarget < 0 || rawTarget > total) {
    return rawTarget;
  }
  for (size_t i = 0; i < offsets.size(); ++i) {
    if (offsets[i] >= rawTarget) {
      return offsets[i];
    }
  }
  return rawTarget;
}

int InkDisplayManager::snapUpToLine(int rawTarget) const {
  GfxRenderer *renderer = _display.getRenderer();
  if (!renderer) {
    return rawTarget;
  }
  std::vector<int> offsets = getLineStartOffsets();
  if (offsets.empty()) {
    return rawTarget;
  }
  int total = offsets.back();
  if (rawTarget < 0 || rawTarget > total) {
    return rawTarget;
  }
  int best = offsets[0];
  for (size_t i = 0; i < offsets.size(); ++i) {
    if (offsets[i] <= rawTarget) {
      best = offsets[i];
    } else {
      break;
    }
  }
  return best;
}

void InkDisplayManager::pushPageHistory(int scrollY) {
  if (_pageHistoryCount >= kMaxPageHistory) {
    for (size_t i = 1; i < kMaxPageHistory; ++i) {
      _pageHistory[i - 1] = _pageHistory[i];
    }
    _pageHistoryCount = kMaxPageHistory - 1;
  }
  _pageHistory[_pageHistoryCount++] = scrollY;
}

bool InkDisplayManager::popPageHistory(int &out) {
  if (_pageHistoryCount == 0) {
    return false;
  }
  out = _pageHistory[--_pageHistoryCount];
  return true;
}

void InkDisplayManager::clearPageHistory() { _pageHistoryCount = 0; }

void InkDisplayManager::adjustPageHistory(int delta) {
  if (delta == 0 || _pageHistoryCount == 0) {
    return;
  }
  int avail = getAvailableHeight();
  size_t writeIdx = 0;
  for (size_t i = 0; i < _pageHistoryCount; ++i) {
    int v = _pageHistory[i] + delta;
    if (v > -avail) {
      _pageHistory[writeIdx++] = v;
    }
  }
  _pageHistoryCount = writeIdx;
}

int InkDisplayManager::computeNextPageTop() const {
  if (_maxScrollY <= 0) {
    return 0;
  }
  if (_scrollY >= _maxScrollY) {
    return _maxScrollY;
  }
  GfxRenderer *renderer = _display.getRenderer();
  int avail = getAvailableHeight();
  if (!renderer || avail <= 0) {
    // Text-mode fallback
    int height = _display.getHeight();
    int step = height > 0 ? (height * 3 / 4) : 600;
    return std::min(_maxScrollY, _scrollY + step);
  }

  int viewportBottom = _scrollY + avail;
  int lineH = renderer->getLineHeight(FONT_NARRATIVE);
  std::vector<int> offsets = getLineStartOffsets();
  size_t n = _wrappedLines.size();

  // 1. Scan narrative lines for the first item not completely drawn in [scrollY, scrollY + avail].
  for (size_t i = 0; i < n; ++i) {
    const auto &w = _wrappedLines[i];
    int drawH = w.isImage ? w.imageHeight : lineH;
    if (drawH < 0) {
      drawH = 0;
    }
    if (offsets[i] + drawH > viewportBottom) {
      int nextTop = offsets[i];
      if (nextTop <= _scrollY) {
        // Single oversized item (e.g. tall image) fills viewport: step by avail.
        return std::min(_maxScrollY, _scrollY + avail);
      }
      return std::min(_maxScrollY, nextTop);
    }
  }

  // 2. All narrative lines fit above viewportBottom.
  if (!_choicesRevealed) {
    return _maxScrollY;
  }

  // 3. Revealed choices:
  //    - Short choice list (<= avail): scroll down just enough (bottom-pinned) so choices
  //      appear cleanly below the narrative without jumping to a lonely blank screen.
  //    - Tall choice list (> avail): advance cleanly by whole choice blocks.
  int narrativeEnd = offsets.empty() ? 0 : offsets.back();
  if (_numChoices > 0) {
    int choicesH = getChoicesHeight();
    if (choicesH <= avail) {
      int bottomPinned = std::max(0, narrativeEnd + choicesH - avail);
      int target = std::max(_scrollY, bottomPinned);
      return std::min(_maxScrollY, target);
    }

    ChoiceLayout l = getChoiceLayout(renderer);
    int choiceTop = narrativeEnd + l.marginY;
    for (int i = 0; i < _numChoices; ++i) {
      if (i > 0) {
        choiceTop += l.choicePadding;
      }
      int lines = std::max((size_t)1, _wrappedChoices[i].size());
      int blockH = getChoiceBlockHeight(l, lines);
      int choiceBottom = choiceTop + blockH;
      if (choiceBottom > viewportBottom) {
        if (i == 0 && _scrollY < narrativeEnd) {
          return std::min(_maxScrollY, narrativeEnd);
        }
        if (choiceTop <= _scrollY) {
          // Single oversized choice taller than viewport: step by avail.
          return std::min(_maxScrollY, _scrollY + avail);
        }
        return std::min(_maxScrollY, choiceTop);
      }
      choiceTop = choiceBottom;
    }
    return _scrollY;
  }

  return _maxScrollY;
}

int InkDisplayManager::computePrevPageTop() const {
  if (_scrollY <= 0) {
    return 0;
  }
  GfxRenderer *renderer = _display.getRenderer();
  int avail = getAvailableHeight();
  if (!renderer || avail <= 0) {
    int height = _display.getHeight();
    int step = height > 0 ? (height * 3 / 4) : 600;
    return std::max(0, _scrollY - step);
  }

  std::vector<int> offsets = getLineStartOffsets();
  int narrativeEnd = offsets.empty() ? 0 : offsets.back();

  // If scrolled inside a tall choice list past narrativeEnd, step up cleanly by choices.
  if (_choicesRevealed && _numChoices > 0 && _scrollY > narrativeEnd) {
    int ideal = _scrollY - avail;
    if (ideal <= narrativeEnd) {
      return narrativeEnd;
    }
    ChoiceLayout l = getChoiceLayout(renderer);
    int choiceTop = narrativeEnd + l.marginY;
    for (int i = 0; i < _numChoices; ++i) {
      if (i > 0) {
        choiceTop += l.choicePadding;
      }
      if (choiceTop >= ideal && choiceTop < _scrollY) {
        return choiceTop;
      }
      int lines = std::max((size_t)1, _wrappedChoices[i].size());
      choiceTop += getChoiceBlockHeight(l, lines);
    }
    return std::max(narrativeEnd, ideal);
  }

  // Find the last narrative line starting strictly before _scrollY so that it
  // lands cleanly inside the bottom of the previous page (zero dropped lines).
  int lineH = renderer->getLineHeight(FONT_NARRATIVE);
  int targetBottom = _scrollY;
  for (size_t i = _wrappedLines.size(); i > 0; --i) {
    size_t idx = i - 1;
    if (offsets[idx] < _scrollY) {
      const auto &w = _wrappedLines[idx];
      int drawH = w.isImage ? w.imageHeight : lineH;
      if (drawH < 0) {
        drawH = 0;
      }
      targetBottom = offsets[idx] + drawH;
      break;
    }
  }

  int ideal = targetBottom - avail;
  if (ideal <= 0) {
    return 0;
  }
  for (size_t i = 0; i < offsets.size(); ++i) {
    if (offsets[i] >= ideal) {
      if (offsets[i] < _scrollY) {
        return offsets[i];
      }
      break;
    }
  }
  // Oversized single line/image immediately above _scrollY: pixel step up.
  return std::max(0, _scrollY - avail);
}

void InkDisplayManager::pageDown() {
  if (!_choicesRevealed) {
    if (isNarrativeEndReached()) {
      revealChoices();
      return;
    }
  } else if (isAllChoicesVisible()) {
    return;
  }
  if (_scrollY >= _maxScrollY) {
    return;
  }
  int next = computeNextPageTop();
  if (next < 0) {
    next = 0;
  }
  if (next > _maxScrollY) {
    next = _maxScrollY;
  }
  if (next == _scrollY) {
    return;
  }
  pushPageHistory(_scrollY);
  _scrollY = next;
  trimScrolledAbove();
}

void InkDisplayManager::pageUp() {
  int prev = 0;
  while (popPageHistory(prev)) {
    if (prev < 0) {
      prev = 0;
    }
    if (prev > _maxScrollY) {
      prev = _maxScrollY;
    }
    if (prev != _scrollY) {
      _scrollY = prev;
      return;
    }
  }
  if (_scrollY <= 0) {
    return;
  }
  int computed = computePrevPageTop();
  if (computed < 0) {
    computed = 0;
  }
  if (computed > _maxScrollY) {
    computed = _maxScrollY;
  }
  if (computed < _scrollY) {
    _scrollY = computed;
  }
}

void InkDisplayManager::updateMaxScrollY() {
  GfxRenderer *renderer = _display.getRenderer();
  if (!renderer)
    return;

  int bottomExtraHeight = _choicesRevealed ? getChoicesHeight() : getIndicatorHeight();
  int narrativeEnd = getNarrativeHeight();
  int documentHeight = narrativeEnd + bottomExtraHeight;
  int availableHeight = getAvailableHeight();

  if (documentHeight <= availableHeight) {
    _maxScrollY = 0;
  } else {
    // Allow prose paging to always start the next page at the exact first unread
    // line (up to the last narrative line) so prose transitions never repeat lines
    // from the previous page. Choice reveal remains bottom-pinned so short choice
    // lists never jump to a lonely blank screen.
    int bottomPinnedMax = documentHeight - availableHeight;
    int lastLineTop = 0;
    if (!_wrappedLines.empty()) {
      int lastH = _wrappedLines.back().getHeight(renderer);
      lastLineTop = std::max(0, narrativeEnd - std::max(0, lastH));
    }
    _maxScrollY = std::max(bottomPinnedMax, lastLineTop);
  }
  if (_scrollY > _maxScrollY) {
    _scrollY = _maxScrollY;
  }
  if (_scrollY < 0) {
    _scrollY = 0;
  }
}

void InkDisplayManager::revealChoices() {
  if (_choicesRevealed)
    return;
  _choicesRevealed = true;
  updateMaxScrollY();

  GfxRenderer *renderer = _display.getRenderer();
  if (!renderer) {
    setScrollToBottom();
    return;
  }

  int avail = getAvailableHeight();
  int narrativeEnd = getNarrativeHeight();
  int choicesH = getChoicesHeight();
  int docEnd = narrativeEnd + choicesH;

  // 1. All choices already fit below the currently visible narrative: reveal in-place.
  if (_scrollY <= narrativeEnd && _scrollY + avail >= docEnd) {
    trimScrolledAbove();
    return;
  }

  // 2. Extra-long choice list taller than one screen: open cleanly at Choice 0 (narrativeEnd).
  // 3. Normal choice list: scroll down just enough (bottom-pinned) so choices appear
  //    cleanly below the narrative without jumping to a lonely blank screen or scrolling up.
  int target;
  if (choicesH > avail) {
    target = narrativeEnd;
  } else {
    int bottomPinned = std::max(0, docEnd - avail);
    target = std::max(_scrollY, bottomPinned);
  }

  if (target < 0) {
    target = 0;
  }
  if (target > _maxScrollY) {
    target = _maxScrollY;
  }
  if (target != _scrollY) {
    pushPageHistory(_scrollY);
    _scrollY = target;
  }
  trimScrolledAbove();
}

void InkDisplayManager::doAutoScroll(int newLinesCount, bool showChoices) {
  int prevScrollY = _scrollY;
  _choicesRevealed = showChoices;
  GfxRenderer *renderer = _display.getRenderer();
  if (!renderer)
    return;

  updateMaxScrollY();
  clearPageHistory();

  int bottomExtraHeight = showChoices ? getChoicesHeight() : getIndicatorHeight();
  int narrativeEnd = getNarrativeHeight();
  int documentHeight = narrativeEnd + bottomExtraHeight;
  int availableHeight = getAvailableHeight();

  if (documentHeight <= availableHeight) {
    _scrollY = 0;
    return;
  }

  int startIndex = std::max(0, (int)_wrappedLines.size() - newLinesCount);
  int oldLinesHeight = 0;
  for (int i = 0; i < startIndex; ++i) {
    int h = _wrappedLines[i].getHeight(renderer);
    if (h > 0) {
      oldLinesHeight += h;
    }
  }
  int newContentHeight = (narrativeEnd - oldLinesHeight) + bottomExtraHeight;

  if (newContentHeight > availableHeight) {
    // Multi-page turn: start cleanly at the first new line.
    _scrollY = std::min(_maxScrollY, oldLinesHeight);
  } else {
    // Short turn: keep continuous feed and never scroll backward past the previous
    // turn's anchor (so a short turn following a short final prose page appends
    // cleanly in-place below the halftoned lines instead of pulling old text back).
    int bottomPinned = std::max(0, documentHeight - availableHeight);
    int anchor = std::min(std::max(0, prevScrollY), oldLinesHeight);
    _scrollY = std::min(_maxScrollY, std::max(anchor, bottomPinned));
  }
  if (_scrollY < 0) {
    _scrollY = 0;
  }
}

void InkDisplayManager::setScrollToBottom() { _scrollY = _maxScrollY; }

void InkDisplayManager::scrollToChoices() {
  if (!_choicesRevealed || _numChoices == 0) {
    return;
  }
  GfxRenderer *renderer = _display.getRenderer();
  if (!renderer) {
    setScrollToBottom();
    return;
  }

  clearPageHistory();

  int avail = getAvailableHeight();
  int narrativeEnd = getNarrativeHeight();
  int choicesH = getChoicesHeight();
  int docEnd = narrativeEnd + choicesH;

  if (choicesH <= avail) {
    int bottomPinned = std::max(0, docEnd - avail);
    _scrollY = std::min(_maxScrollY, bottomPinned);
  } else {
    // Tall choice list: jump to top of choices then ensure selected choice is visible.
    _scrollY = std::min(_maxScrollY, narrativeEnd);
    scrollToSelectedChoice();
  }

  if (_scrollY < 0) {
    _scrollY = 0;
  }
  if (_scrollY > _maxScrollY) {
    _scrollY = _maxScrollY;
  }
  trimScrolledAbove();
}

void InkDisplayManager::scrollToSelectedChoice() {
  GfxRenderer *renderer = _display.getRenderer();
  if (!renderer || _numChoices == 0)
    return;
  if (_selectedChoice < 0 || _selectedChoice >= _numChoices)
    return;

  ChoiceLayout l = getChoiceLayout(renderer);
  int avail = getAvailableHeight();
  int narrativeEnd = getNarrativeHeight();

  int choiceTop = narrativeEnd + l.marginY;
  for (int i = 0; i < _selectedChoice; ++i) {
    int lines = std::max((size_t)1, _wrappedChoices[i].size());
    choiceTop += getChoiceBlockHeight(l, lines) + l.choicePadding;
  }
  int selLines = std::max((size_t)1, _wrappedChoices[_selectedChoice].size());
  int selHeight = getChoiceBlockHeight(l, selLines);
  int choiceBottom = choiceTop + selHeight;

  int oldScrollY = _scrollY;
  if (choiceTop < _scrollY) {
    _scrollY = (_selectedChoice == 0) ? narrativeEnd : choiceTop;
  } else if (choiceBottom > _scrollY + avail) {
    if (selHeight > avail) {
      _scrollY = choiceTop;
    } else {
      _scrollY = choiceBottom - avail;
    }
  }

  // Keep narrative line-aligned when scrolling within the narrative region,
  // as long as the selected choice stays completely inside the viewport.
  if (_scrollY != oldScrollY && _scrollY < narrativeEnd) {
    int snapped = (_scrollY > oldScrollY) ? snapDownToLine(_scrollY)
                                          : snapUpToLine(_scrollY);
    if (snapped <= choiceTop && choiceBottom <= snapped + avail) {
      _scrollY = snapped;
    }
  }

  if (_scrollY < 0)
    _scrollY = 0;
  if (_scrollY > _maxScrollY)
    _scrollY = _maxScrollY;
  trimScrolledAbove();
}

bool InkDisplayManager::isNarrativeEndReached() const {
  if (_wrappedLines.empty()) {
    return true;
  }
  GfxRenderer *renderer = _display.getRenderer();
  if (!renderer) {
    return _scrollY >= _maxScrollY;
  }
  int avail = getAvailableHeight();
  std::vector<int> offsets = getLineStartOffsets();
  size_t lastIdx = _wrappedLines.size() - 1;
  const auto &last = _wrappedLines[lastIdx];
  int drawH = last.isImage ? last.imageHeight : renderer->getLineHeight(FONT_NARRATIVE);
  if (drawH < 0) {
    drawH = 0;
  }
  return (_scrollY + avail >= offsets[lastIdx] + drawH);
}

bool InkDisplayManager::isAllChoicesVisible() const {
  if (_numChoices == 0) {
    return true;
  }
  GfxRenderer *renderer = _display.getRenderer();
  if (!renderer) {
    return true;
  }
  if (!_choicesRevealed) {
    return false;
  }
  int avail = getAvailableHeight();
  int narrativeEnd = getNarrativeHeight();
  int docEnd = narrativeEnd + getChoicesHeight();
  return (_scrollY <= narrativeEnd + 2) && (_scrollY + avail >= docEnd - 2);
}

bool InkDisplayManager::isChoicesVisible() const {
  if (_numChoices == 0)
    return true;
  GfxRenderer *renderer = _display.getRenderer();
  if (!renderer)
    return true;

  if (_choicesRevealed && isAllChoicesVisible()) {
    return true;
  }
  return (_scrollY >= _maxScrollY - 2);
}

bool InkDisplayManager::isAnyChoiceVisible() const {
  if (_numChoices == 0) {
    return true;
  }
  GfxRenderer *renderer = _display.getRenderer();
  if (!renderer) {
    return true;
  }
  if (!_choicesRevealed) {
    return false;
  }
  ChoiceLayout l = getChoiceLayout(renderer);
  int avail = getAvailableHeight();
  int choiceTop = getNarrativeHeight() + l.marginY;
  for (int i = 0; i < _numChoices; ++i) {
    if (i > 0) {
      choiceTop += l.choicePadding;
    }
    int lines = std::max((size_t)1, _wrappedChoices[i].size());
    int blockH = getChoiceBlockHeight(l, lines);
    int choiceBottom = choiceTop + blockH;
    bool visible = (blockH > avail)
                       ? (choiceBottom > _scrollY && choiceTop < _scrollY + avail)
                       : (choiceTop >= _scrollY && choiceBottom <= _scrollY + avail);
    if (visible) {
      return true;
    }
    choiceTop = choiceBottom;
  }
  return false;
}

bool InkDisplayManager::isSelectedChoiceVisible() const {
  if (_numChoices == 0) {
    return true;
  }
  GfxRenderer *renderer = _display.getRenderer();
  if (!renderer) {
    return true;
  }
  if (!_choicesRevealed || _selectedChoice < 0 || _selectedChoice >= _numChoices) {
    return false;
  }
  ChoiceLayout l = getChoiceLayout(renderer);
  int avail = getAvailableHeight();
  int choiceTop = getNarrativeHeight() + l.marginY;
  for (int i = 0; i < _selectedChoice; ++i) {
    int lines = std::max((size_t)1, _wrappedChoices[i].size());
    choiceTop += getChoiceBlockHeight(l, lines) + l.choicePadding;
  }
  int selLines = std::max((size_t)1, _wrappedChoices[_selectedChoice].size());
  int blockH = getChoiceBlockHeight(l, selLines);
  int choiceBottom = choiceTop + blockH;
  if (blockH > avail) {
    return (choiceBottom > _scrollY && choiceTop < _scrollY + avail);
  }
  return (choiceTop >= _scrollY && choiceBottom <= _scrollY + avail);
}

int InkDisplayManager::getChoiceIndexAtY(int touchY) const {
  if (_numChoices == 0 || !_choicesRevealed)
    return -1;
  GfxRenderer *renderer = _display.getRenderer();
  if (!renderer)
    return -1;

  ChoiceLayout l = getChoiceLayout(renderer);
  int height = _display.getHeight();
  int avail = getAvailableHeight();
  int clipTop = l.marginY;
  int clipBottom = height - l.marginY;

  int docY = l.marginY - _scrollY + getNarrativeHeight() + l.marginY;

  for (int i = 0; i < _numChoices; ++i) {
    if (i > 0)
      docY += l.choicePadding;

    int lines = std::max((size_t)1, _wrappedChoices[i].size());
    int choiceBlockHeight = getChoiceBlockHeight(l, lines);

    bool visible = (choiceBlockHeight > avail)
                       ? (docY + choiceBlockHeight > clipTop && docY < clipBottom)
                       : (docY >= clipTop && docY + choiceBlockHeight <= clipBottom);

    if (visible && touchY >= docY && touchY < docY + choiceBlockHeight) {
      return i;
    }

    docY += choiceBlockHeight;
  }
  return -1;
}

void InkDisplayManager::redraw(InkStoryManager &storyManager,
                               AppSettings &settings, int &refreshCount) {
  _display.clear();

  GfxRenderer *renderer = _display.getRenderer();
  if (!renderer) {
    // Text-mode
    for (const auto &line : _wrappedLines) {
      std::string s;
      for (const auto &r : line.block.runs)
        s += r.text;
      _display.drawNarrativeLine(s.c_str());
    }
    if (_numChoices > 0) {
      _display.drawSeparator();
      if (!_choicesRevealed) {
        _display.drawNarrativeLine("    [ v ]");
      } else {
        for (int i = 0; i < _numChoices; ++i) {
          _display.drawChoiceLine(i, _choiceText[i].c_str(), i == _selectedChoice);
        }
      }
    }
    if (settings.refreshInterval > 0 &&
        refreshCount >= settings.refreshInterval) {
      refreshCount = 0;
      _display.fullRefresh();
    } else {
      _display.present();
    }
    return;
  }

  int width = _display.getWidth();
  int height = _display.getHeight();

  int marginX = settings.marginPx;
  int narrativeWidth = width - (2 * marginX);

  ChoiceLayout l = getChoiceLayout(renderer);
  int clipTop = l.marginY;
  int clipBottom = height - l.marginY;
  int avail = getAvailableHeight();
  int narrativeLineH = renderer->getLineHeight(FONT_NARRATIVE);

  int y = l.marginY - _scrollY;

  for (const auto &w : _wrappedLines) {
    int itemHeight = w.getHeight(renderer);
    if (!w.block.isEmpty() || w.isImage) {
      int drawHeight = w.isImage ? w.imageHeight : narrativeLineH;
      bool lineVisible;
      if (w.isImage) {
        // Allow partial image rendering clipped cleanly to [clipTop, clipBottom].
        // computeNextPageTop() still snaps any bottom-clipped image to the top on
        // the next pageDown(), guaranteeing a full uncropped view for images <= avail.
        lineVisible = (y + w.imageHeight > clipTop) && (y < clipBottom);
      } else {
        // Narrative text: whole lines only within [marginY, height - marginY].
        lineVisible = (y >= clipTop) && (y + drawHeight <= clipBottom);
      }
      if (lineVisible) {
        if (w.isImage) {
          InkStoryManager::ImageMeta meta;
          if (storyManager.getImageMeta(w.imagePath.c_str(), meta) &&
              storyManager.getMediaFile()) {
            ImageWidget::draw(*renderer, storyManager.getMediaFile(),
                              meta.offset, meta.size, meta.width, meta.height,
                              marginX, y, narrativeWidth, w.imageHeight,
                              clipTop, clipBottom);
          } else {
            int rectTop = std::max(y, clipTop);
            int rectBottom = std::min(y + w.imageHeight, clipBottom);
            if (rectBottom > rectTop) {
              renderer->setHalftone(true);
              renderer->fillRect(marginX, rectTop, narrativeWidth,
                                 rectBottom - rectTop, true);
              renderer->setHalftone(false);
            }
          }
        } else {
          renderer->setHalftone(w.isOld);
          renderer->drawRichText(FONT_NARRATIVE, marginX, y, w.block);
          renderer->setHalftone(false);
        }
      }
    }
    y += itemHeight;
  }

  bool inlineIndicatorDrawn = false;

  if (_numChoices > 0) {
    int sepY = y + (l.marginY / 2);
    y += l.marginY;

    if (!_choicesRevealed) {
      int triSize = 12;
      int triHeight = (triSize + 1) / 2;
      int triX = marginX + (narrativeWidth - triSize) / 2;
      int triY = y + 4;
      // Draw separator + inline triangle together only if both fit (no dangling separator).
      if (sepY >= clipTop && triY + triHeight <= clipBottom) {
        renderer->fillRect(marginX, sepY, narrativeWidth, 2, true);
        renderer->drawDownTriangleIcon(triX, triY, triSize, true);
        inlineIndicatorDrawn = true;
      }
    } else {
      // Only draw the separator if Choice 0 will actually render below it.
      int firstLines = std::max((size_t)1, _wrappedChoices[0].size());
      int firstHeight = getChoiceBlockHeight(l, firstLines);
      bool firstChoiceVisible = (firstHeight > avail)
                                    ? (y + firstHeight > clipTop && y < clipBottom)
                                    : (y >= clipTop && y + firstHeight <= clipBottom);
      if (firstChoiceVisible && sepY >= clipTop && sepY + 2 <= clipBottom) {
        renderer->fillRect(marginX, sepY, narrativeWidth, 2, true);
      }

      int indicatorWidth = 24;

      for (int i = 0; i < _numChoices; ++i) {
        if (i > 0)
          y += l.choicePadding;

        bool isSelected = (i == _selectedChoice) && (_blinkingChoice != i);
        int choiceBlockLines = std::max((size_t)1, _wrappedChoices[i].size());
        int textHeight = choiceBlockLines * l.choiceLineHeight;
        int choiceBlockHeight = getChoiceBlockHeight(l, choiceBlockLines);
        int verticalOffset = (choiceBlockHeight - textHeight) / 2;

        bool choiceVisible;
        if (choiceBlockHeight > avail) {
          choiceVisible = (y + choiceBlockHeight > clipTop) && (y < clipBottom);
        } else {
          choiceVisible = (y >= clipTop) && (y + choiceBlockHeight <= clipBottom);
        }

        if (choiceVisible) {
          if (isSelected) {
            int rectTop = std::max(y, clipTop);
            int rectBottom = std::min(y + choiceBlockHeight, clipBottom);
            if (rectBottom > rectTop) {
              renderer->fillRect(marginX - 4, rectTop, narrativeWidth + 8,
                                 rectBottom - rectTop, true);
            }
          }

          // If selected (inverted), text and indicator are drawn white on solid black background.
          // If unselected or blinking, text and indicator are drawn black on white background.
          bool textBlack = !isSelected;
          int iconSize = 10;
          int iconX = marginX + 4;

          if (_wrappedChoices[i].empty()) {
            if (isSelected) {
              int iconY = y + verticalOffset + (l.choiceLineHeight - iconSize) / 2;
              if (iconY >= clipTop && iconY + iconSize <= clipBottom) {
                renderer->drawTriangleIcon(iconX, iconY, iconSize, textBlack);
              }
            }
          } else {
            int textY = y + verticalOffset;
            for (size_t l_idx = 0; l_idx < _wrappedChoices[i].size(); ++l_idx) {
              if (textY >= clipTop && textY + l.choiceLineHeight <= clipBottom) {
                if (l_idx == 0 && isSelected) {
                  renderer->drawTriangleIcon(
                      iconX, textY + (l.choiceLineHeight - iconSize) / 2,
                      iconSize, textBlack);
                }
                renderer->drawRichText(FONT_CHOICE, marginX + indicatorWidth,
                                       textY, _wrappedChoices[i][l_idx],
                                       textBlack);
              }
              textY += l.choiceLineHeight;
            }
          }
        }
        y += choiceBlockHeight;
      }
    }
  }

  bool showBottomTriangle =
      (_choicesRevealed && !isChoicesVisible()) ||
      (!_choicesRevealed && _numChoices > 0 && !inlineIndicatorDrawn);
  if (showBottomTriangle) {
    int triSize = 12;
    int triX = marginX + (narrativeWidth - triSize) / 2;
    int triY = height - 14;
    renderer->drawDownTriangleIcon(triX, triY, triSize, true);
  }

  if (settings.refreshInterval > 0 &&
      refreshCount >= settings.refreshInterval) {
    refreshCount = 0;
    _display.fullRefresh();
  } else {
    _display.present();
  }
}

void InkDisplayManager::flashChoiceActivation(InkStoryManager& storyManager, AppSettings& settings, int choiceIdx) {
  _selectedChoice = choiceIdx;
  if (!settings.touchChoicesEnabled) {
    return;
  }
  int dummyRefresh = 0;

  // Single crisp blink acknowledgment (Regular <-> Inverted)
  // 1. Blink to Regular (white background, black text)
  _blinkingChoice = choiceIdx;
  redraw(storyManager, settings, dummyRefresh);
#ifdef PLATFORM_NATIVE
  delay(140);
#endif

  // 2. Return to Inverted (solid black background, white text)
  _blinkingChoice = -1;
  redraw(storyManager, settings, dummyRefresh);
#ifdef PLATFORM_NATIVE
  delay(140);
#endif
}
