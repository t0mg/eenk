#pragma once

#ifdef EENK_ENABLE_ZCODE

#include "hal/IDisplay.h"
#include "hal/IFrontlight.h"
#include "hal/IInput.h"
#include "hal/IStorage.h"
#include "os/AppSettings.h"
#include "ui/BatteryWidget.h"

#include <eenk/EenkZSession.h>

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

// Standalone eenk firmware Z-machine interactive fiction runtime (X4 Pro,
// Seeed Sticky, and native SDL simulator). Shares the complete Z-machine VM,
// game-agnostic lexicon, Blorb loader, Quetzal serializer, and grammar-aware
// Smart Strip controller with eenk-dessen via lib/EenkZCore (eenk::ZSession),
// and pairs them with GfxRenderer + FreeInkUI's built-in QWERTY/AZERTY OSK.
class ZMachineEngine {
 public:
  enum class SheetTab {
    Move = 0,
    Actions = 1,
    Words = 2,
    History = 3,
  };

  ZMachineEngine(IDisplay& display, IInput& input, IStorage& storage);
  ~ZMachineEngine() = default;

  void setFrontlight(IFrontlight* fl) { _frontlight = fl; }
  void setBatteryWidget(BatteryWidget* bw) { _batteryWidget = bw; }
  void applySettings(const AppSettings& settings);

  bool loadStoryFromPath(const char* storyPath);
  bool loadStoryFromMemory(const uint8_t* data, size_t size, const char* storyPath = nullptr);

  void update();
  bool saveProgress();

  bool isDone() const { return _done; }
  bool shouldSleep() const { return _shouldSleep; }
  const std::string& storyTitle() const { return _session.storyTitle(); }

  // Hooks for native golden screenshot & unit tests
  void setActiveTab(SheetTab tab) { _activeTab = tab; }
  void renderFull(bool forceFullRefresh = false);
  void renderKeyboardOverlay(const std::string& draft, bool shifted = false, bool symbols = false);
  eenk::ZSession& session() { return _session; }

 private:
  struct RectHit {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    bool contains(int px, int py) const {
      return px >= x && px < x + w && py >= y && py < y + h;
    }
  };

  struct WordSpan {
    std::string text;
    std::string dictWord;
    bool tappable = false;
    int x = 0;
    int w = 0;
  };

  struct VisualLine {
    std::vector<WordSpan> spans;
    eenk::ZParagraphStyle style = eenk::ZParagraphStyle::Regular;
    bool isCommandEcho = false;
    bool isOld = false;
    bool isBlank = false;
    int height = 0;
  };

  struct ParaWrapCache {
    uint32_t id = 0;
    std::vector<VisualLine> lines;
  };

  struct ProseWordHit {
    RectHit rect;
    std::string word;
  };

  struct ChipHit {
    RectHit rect;
    std::string role;
    std::string label;
    std::string value;
  };

  struct SheetGeometry {
    int topBarH = 0;
    int upperH = 0;
    int vpTop = 0;
    int vpBot = 0;
    int sheetY = 0;
    int cmdBarY = 0;
    int cmdBarH = 0;
    int autoStripY = 0;
    int autoStripH = 0;
    int tabBarY = 0;
    int tabBarH = 0;
    int deckX = 0;
    int deckY = 0;
    int deckW = 0;
    int deckH = 0;
    int gridX = 0;
    int gridY = 0;
    int gridW = 0;
    int gridH = 0;
  };

  IDisplay& _display;
  IInput& _input;
  IStorage& _storage;
  IFrontlight* _frontlight = nullptr;
  BatteryWidget* _batteryWidget = nullptr;
  AppSettings _settings = AppSettings::defaults();

  eenk::ZSession _session;
  std::string _storyPath;
  std::string _savePath;

  std::vector<VisualLine> _visualLines;
  std::vector<ParaWrapCache> _wrapCache;
  int _cachedWrapWidth = 0;
  int _cachedWrapFontId = -1;
  int _cachedWrapLineH = 0;

  std::vector<ProseWordHit> _proseHits;
  std::vector<ChipHit> _cmdBarHits;
  std::vector<ChipHit> _sheetHits;
  RectHit _backBtnRect{};
  RectHit _menuBtnRect{};
  RectHit _scrollUpRect{};
  RectHit _scrollDownRect{};

  SheetTab _activeTab = SheetTab::Move;
  int _actionsPage = 0;
  int _wordsPage = 0;
  int _scrollY = 0;
  int _totalContentH = 0;
  size_t _lastTurnFirstLine = 0;
  int _refreshCount = 0;
  bool _dirtySave = false;
  bool _done = false;
  bool _shouldSleep = false;

  int narrativeFontId() const;
  int narrativeLineHeight() const;
  int marginX() const;
  SheetGeometry computeGeometry() const;

  void advanceVM(bool showDot = false);
  void executeCommand(const std::string& rawCmd);
  void executeSingleChar(uint8_t zscii);
  bool loadSavedProgress();

  void wrapParagraph(const eenk::ZParagraph& p, int maxWidth,
                     std::vector<VisualLine>& outLines) const;
  void rebuildTranscriptLayout();
  void scrollToTurnStart(size_t firstLine);

  void showLoadingDot();
  void drawTopBar(const SheetGeometry& g);
  void drawUpperWindow(const SheetGeometry& g);
  void drawTranscript(const SheetGeometry& g);
  void drawCommandAndAutoStrip(const SheetGeometry& g);
  void drawTabBar(const SheetGeometry& g);
  void drawPaletteGrid(const SheetGeometry& g);
  void drawSheet(const SheetGeometry& g);

  void drawChipButton(int x, int y, int w, int h, const std::string& label,
                      bool submit, int fontId) const;
  void drawPillButton(int x, int y, int w, int h, const std::string& label,
                      bool submit, int fontId) const;
  void drawPagerButton(int x, int y, int w, int h, int page, int totalPages) const;
  void drawCornerReturnGlyph(int x, int y, int w, int h) const;
  void drawEyeIcon(int x, int y, int w, int h) const;
  void drawBackspaceIcon(int x, int y, int w, int h, bool disabled) const;
  void drawReturnIcon(int x, int y, int w, int h, bool disabled) const;

  bool runStoryMenu();
  std::string runFreeInkKeyboardModal();
  void handleTap(int tx, int ty);
};

#endif  // EENK_ENABLE_ZCODE
