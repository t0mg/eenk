#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <stdio.h>
#include <unity.h>

#ifdef _WIN32
#include <direct.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#ifdef PLATFORM_NATIVE
#include "hal/sdl/mock/FS.h"
#endif

#ifdef PLATFORM_NATIVE
#include "GfxRenderer.h"
#include "InkRichTextParser.h"
#include "StreamingEpdFont.h"
#include "StreamingEpdFontFamily.h"
#include "book/BookEngine.h"
#include "engine/InkEngine.h"
#include <choice.h>
#include "hal/sdl/mock/EInkDisplay.h"
#include "os/AppSettings.h"
#include "os/BootManager.h"
#include "os/SdFontCatalogue.h"
#include "ui/BatteryWidget.h"

#define FRAME_W 800
#include "engine/StorySaveManager.h"
#include "ui/FooterWidget.h"
#include "ui/ImageWidget.h"
#include "ui/Library.h"
#include "ui/MenuModalWidget.h"
#include "ui/ModalDialogWidget.h"
#include "ui/NeuStyle.h"
#include "i18n/I18n.h"
#include "os/ContentFiles.h"
#include <Utf8.h>
#include "ui/QuickMenuWidget.h"
#include "ui/SettingsView.h"
#include "ui/StoryMetadata.h"
#include "ui/SystemUI.h"
#include <builtinFonts/literata_medium_2b.h>
#include <builtinFonts/literata_medium_bold_2b.h>
#include <builtinFonts/literata_medium_italic_2b.h>
#include <builtinFonts/literata_small_2b.h>
#include <builtinFonts/literata_small_bold_2b.h>
#include <builtinFonts/literata_small_italic_2b.h>
#include <builtinFonts/reader_2b.h>
#include <builtinFonts/reader_bold_2b.h>
#include <builtinFonts/reader_italic_2b.h>
#include <builtinFonts/reader_medium_2b.h>
#include <builtinFonts/reader_medium_bold_2b.h>
#include <builtinFonts/reader_medium_italic_2b.h>
#include <builtinFonts/syne_bold_10.h>
#include <builtinFonts/ui_10.h>
#include <builtinFonts/ui_12.h>
#include <builtinFonts/ui_bold_12.h>
#include <cstdio>

#endif

#include "ScriptDetector.h"

void setUp(void) {
  // set stuff up here
}

void tearDown(void) {
  // clean stuff up here
}

void test_script_detector(void) {
  TEST_ASSERT_EQUAL(ScriptDetector::Script::LATIN,
                    ScriptDetector::classify("Hello"));
  TEST_ASSERT_EQUAL(ScriptDetector::Script::ARABIC,
                    ScriptDetector::classify("مرحبا"));
  TEST_ASSERT_EQUAL(ScriptDetector::Script::THAI,
                    ScriptDetector::classify("สวัสดี"));
}

#ifdef PLATFORM_NATIVE
void test_sd_font_catalogue(void) {
  SdFontCatalogue cat;
  cat.scan(); // Should pick up kBuiltinFonts and any .epdfont files in fonts/
              // directory

  TEST_ASSERT_GREATER_THAN(0, cat.getCount());

  // Check first font is a builtin (e.g. Sans)
  bool foundBuiltin = false;
  for (size_t i = 0; i < cat.getCount(); i++) {
    if (cat.getEntries()[i].path[0] == '\0') {
      foundBuiltin = true;
      break;
    }
  }
  TEST_ASSERT_TRUE(foundBuiltin);
}
#endif

#ifdef PLATFORM_NATIVE
void saveBMP(const char *filename, const uint8_t *frameBuffer, int width,
             int height) {
  std::string fn(filename);
  size_t lastSlash = fn.find_last_of("/\\");
  if (lastSlash != std::string::npos) {
    std::string dir = fn.substr(0, lastSlash);
#ifdef _WIN32
    _mkdir(dir.c_str());
#else
    mkdir(dir.c_str(), 0755);
#endif
  }

  FILE *f = fopen(filename, "wb");
  if (!f)
    return;

  int rowSize = ((width + 31) / 32) * 4;
  int imageSize = rowSize * height;
  int fileSize = 14 + 40 + 8 + imageSize;

  uint8_t fileHeader[14] = {'B',
                            'M',
                            (uint8_t)(fileSize),
                            (uint8_t)(fileSize >> 8),
                            (uint8_t)(fileSize >> 16),
                            (uint8_t)(fileSize >> 24),
                            0,
                            0,
                            0,
                            0,
                            62,
                            0,
                            0,
                            0};

  uint8_t infoHeader[40] = {40,
                            0,
                            0,
                            0,
                            (uint8_t)(width),
                            (uint8_t)(width >> 8),
                            (uint8_t)(width >> 16),
                            (uint8_t)(width >> 24),
                            (uint8_t)(-height),
                            (uint8_t)(-height >> 8),
                            (uint8_t)(-height >> 16),
                            (uint8_t)(-height >> 24),
                            1,
                            0,
                            1,
                            0,
                            0,
                            0,
                            0,
                            0,
                            (uint8_t)(imageSize),
                            (uint8_t)(imageSize >> 8),
                            (uint8_t)(imageSize >> 16),
                            (uint8_t)(imageSize >> 24),
                            0,
                            0,
                            0,
                            0,
                            0,
                            0,
                            0,
                            0,
                            2,
                            0,
                            0,
                            0,
                            2,
                            0,
                            0,
                            0};

  uint8_t colorTable[8] = {0, 0, 0, 0, 255, 255, 255, 0};

  fwrite(fileHeader, 1, 14, f);
  fwrite(infoHeader, 1, 40, f);
  fwrite(colorTable, 1, 8, f);

  uint8_t *rotatedBuffer = new uint8_t[imageSize];
  for (int i = 0; i < imageSize; i++)
    rotatedBuffer[i] = 0;

  int panelWidth = height; // In PortraitInverted: physical panel width = height
  int panelWidthBytes = (panelWidth + 7) / 8;

  for (int y = 0; y < height; y++) {
    for (int x = 0; x < width; x++) {
      int hw_x = (panelWidth - 1) - y;
      int hw_y = x;
      uint32_t idx = hw_y * panelWidthBytes + (hw_x / 8);
      uint8_t bit = 7 - (hw_x % 8);
      bool isWhite = (frameBuffer[idx] & (1 << bit)) != 0;
      if (isWhite) {
        rotatedBuffer[y * rowSize + (x / 8)] |= (1 << (7 - (x % 8)));
      }
    }
  }

  // Write pixel data
  fwrite(rotatedBuffer, 1, imageSize, f);
  delete[] rotatedBuffer;

  fclose(f);
  printf("Saved screenshot to %s\n", filename);
}

class TestDisplay : public IDisplay {
public:
  int _width;
  int _height;
  EInkDisplay eink;
  GfxRenderer renderer;
  EpdFont sysFontNormal;
  EpdFontFamily sysFamilyNormal;
  EpdFont sysFontBold;
  EpdFontFamily sysFamilyBold;
  EpdFont sysFontSmall;
  EpdFontFamily sysFamilySmall;
  EpdFont sysFontHeading;
  EpdFontFamily sysFamilyHeading;

  EpdFont readerNormal;
  EpdFont readerBold;
  EpdFont readerItalic;
  EpdFontFamily readerFamily;

  EpdFont readerSmall;
  EpdFont readerSmallBold;
  EpdFont readerSmallItalic;
  EpdFontFamily readerFamilySmall;

  EpdFont literataNormal;
  EpdFont literataBold;
  EpdFont literataItalic;
  EpdFontFamily literataFamily;

  EpdFont literataSmallNormal;
  EpdFont literataSmallBold;
  EpdFont literataSmallItalic;
  EpdFontFamily literataSmallFamily;

  explicit TestDisplay(int w = 480, int h = 800)
      : _width(w), _height(h), eink(h, w), renderer(eink),
        sysFontNormal(&ui_12), sysFamilyNormal(&sysFontNormal),
        sysFontBold(&ui_bold_12), sysFamilyBold(&sysFontBold),
        sysFontSmall(&ui_10), sysFamilySmall(&sysFontSmall),
        sysFontHeading(&syne_bold_10), sysFamilyHeading(&sysFontHeading),
        readerNormal(&reader_medium_2b), readerBold(&reader_medium_bold_2b),
        readerItalic(&reader_medium_italic_2b),
        readerFamily(&readerNormal, &readerBold, &readerItalic),
        readerSmall(&reader_2b), readerSmallBold(&reader_bold_2b),
        readerSmallItalic(&reader_italic_2b),
        readerFamilySmall(&readerSmall, &readerSmallBold, &readerSmallItalic),
        literataNormal(&literata_medium_2b),
        literataBold(&literata_medium_bold_2b),
        literataItalic(&literata_medium_italic_2b),
        literataFamily(&literataNormal, &literataBold, &literataItalic),
        literataSmallNormal(&literata_small_2b),
        literataSmallBold(&literata_small_bold_2b),
        literataSmallItalic(&literata_small_italic_2b),
        literataSmallFamily(&literataSmallNormal, &literataSmallBold,
                            &literataSmallItalic) {
    renderer.begin();
    renderer.setOrientation(GfxRenderer::PortraitInverted);
    // Fallback
    renderer.insertFont(0, sysFamilyNormal);
    // SystemUI
    renderer.insertFont(10, sysFamilyNormal);
    renderer.insertFont(11, sysFamilyBold);
    // BatteryWidget
    renderer.insertFont(20, sysFamilySmall);
    // Library
    renderer.insertFont(30, sysFamilyNormal);
    renderer.insertFont(31, sysFamilyBold);
    renderer.insertFont(32, sysFamilySmall);
    // SettingsView
    renderer.insertFont(33, sysFamilySmall);

    // Global Heading Font for FooterWidget
    renderer.insertFont(NeuStyle::FONT_HEADING, sysFamilyHeading);

    // Test Fonts
    renderer.insertFont(50, readerFamily);
    renderer.insertFont(60, readerFamilySmall);
    renderer.insertFont(70, literataFamily);
    renderer.insertFont(71, literataSmallFamily);
  }
  void clear() override { eink.clearScreen(0xFF); }
  void present() override {}
  void fullRefresh() override {}
  int getWidth() const override { return _width; }
  int getHeight() const override { return _height; }
  GfxRenderer *getRenderer() override { return &renderer; }
};

class MockInput : public IInput {
public:
  ButtonEvent pollInput() override {
    return ButtonEvent::QUIT; // Forces UI run() loops to exit immediately after
                              // one render
  }
  uint32_t getLastActivityTime() const override { return 0; }
  void setAutoSleepTimeout(uint16_t seconds) override {}
  void resetActivityTimer() override {}
};

class QueueMockInput : public IInput {
public:
  std::vector<ButtonEvent> queue;
  size_t index = 0;
  struct Tap {
    int x, y;
  };
  mutable std::vector<Tap> tapQueue;
  mutable size_t tapIdx = 0;

  void push(ButtonEvent ev) { queue.push_back(ev); }
  void pushTap(int x, int y) { tapQueue.push_back({x, y}); }
  ButtonEvent pollInput() override {
    if (index < queue.size()) {
      return queue[index++];
    }
    return ButtonEvent::NONE;
  }
  bool getTouchPosition(int &x, int &y) const override {
    if (tapIdx < tapQueue.size()) {
      x = tapQueue[tapIdx].x;
      y = tapQueue[tapIdx].y;
      tapIdx++;
      return true;
    }
    x = -1;
    y = -1;
    return false;
  }
  uint32_t getLastActivityTime() const override { return 0; }
  void setAutoSleepTimeout(uint16_t seconds) override {}
  void resetActivityTimer() override {}
};

void test_battery_widget_screenshot(void) {
  TestDisplay display;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);

  display.clear();
  // Usually drawn in the top right corner inside the black header
  display.renderer.fillRect(0, 0, display.getWidth(), 40, true);
  widget.draw(display.getWidth() - widget.getWidth() - 8,
              (40 - widget.getHeight()) / 2, true);
  widget.draw(display.getWidth() - widget.getWidth() - 8,
              (40 - widget.getHeight()) / 2 + 40, false);
  saveBMP("test/golden/test_battery_widget.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_battery_percentage_interpolation(void) {
  TEST_ASSERT_EQUAL_UINT16(0, BatteryWidget::percentageFromMillivolts(0));
  TEST_ASSERT_EQUAL_UINT16(0, BatteryWidget::percentageFromMillivolts(3450));
  TEST_ASSERT_EQUAL_UINT16(10, BatteryWidget::percentageFromMillivolts(3680));
  TEST_ASSERT_EQUAL_UINT16(50, BatteryWidget::percentageFromMillivolts(3820));
  TEST_ASSERT_EQUAL_UINT16(90, BatteryWidget::percentageFromMillivolts(4060));
  TEST_ASSERT_EQUAL_UINT16(94, BatteryWidget::percentageFromMillivolts(4114));
  TEST_ASSERT_EQUAL_UINT16(95, BatteryWidget::percentageFromMillivolts(4130));
  TEST_ASSERT_EQUAL_UINT16(100, BatteryWidget::percentageFromMillivolts(4200));
  TEST_ASSERT_EQUAL_UINT16(100, BatteryWidget::percentageFromMillivolts(4300));
}

static void ensure_test_story_media(bool forceRebuild = false) {
  FILE *f = fopen("test/story/story.media", "rb");
  if (!f || forceRebuild) {
    if (f)
      fclose(f);
    int res = system("node test/build_test_story.js");
    (void)res;
  } else {
    fclose(f);
  }
}

class TestLibrary : public Library {
public:
  TestLibrary(IDisplay &display, IInput &input, BatteryWidget &battery,
              IFrontlight *frontlight, AppSettings &settings)
      : Library(display, input, battery, frontlight, settings) {}

protected:
  void scanSD() override {
    clearEntries();
    _numEntries = 8;

    snprintf(_entries[0].title, sizeof(_entries[0].title),
             "The Hitchhiker's Guide");
    snprintf(_entries[0].author, sizeof(_entries[0].author), "Douglas Adams");
    snprintf(_entries[0].path, sizeof(_entries[0].path),
             "test/story/story.bin");
    _entries[0].sizeBytes = 1500000;
    _entries[0].hasMetadata = true;
    _entries[0].hasSave = true;
    _entries[0].isCurrentlyLoaded = true;
    parseThumbMetadata(_entries[0]);

    snprintf(_entries[1].title, sizeof(_entries[1].title),
             "Zork I: The Great Underground Empire Very Long Title That "
             "Doesn't Fit");
    snprintf(_entries[1].author, sizeof(_entries[1].author), "Infocom");
    _entries[1].sizeBytes = 105000;
    _entries[1].hasMetadata = true;
    _entries[1].hasSave = false;
    _entries[1].isCurrentlyLoaded = false;

    snprintf(_entries[2].title, sizeof(_entries[2].title), "Anchorhead");
    snprintf(_entries[2].author, sizeof(_entries[2].author), "Michael Gentry");
    _entries[2].sizeBytes = 800000;
    _entries[2].hasMetadata = true;
    _entries[2].hasSave = true;

    snprintf(_entries[3].title, sizeof(_entries[3].title),
             "A Mind Forever Voyaging");
    snprintf(_entries[3].author, sizeof(_entries[3].author), "Steve Meretzky");
    _entries[3].sizeBytes = 250000;
    _entries[3].hasMetadata = true;
    _entries[3].hasSave = false;

    snprintf(_entries[4].title, sizeof(_entries[4].title), "Spider and Web");
    snprintf(_entries[4].author, sizeof(_entries[4].author), "Andrew Plotkin");
    _entries[4].sizeBytes = 320000;
    _entries[4].hasMetadata = true;
    _entries[4].hasSave = true;

    snprintf(_entries[5].title, sizeof(_entries[5].title), "Photopia");
    snprintf(_entries[5].author, sizeof(_entries[5].author), "Adam Cadre");
    _entries[5].sizeBytes = 150000;
    _entries[5].hasMetadata = true;
    _entries[5].hasSave = false;

    snprintf(_entries[6].title, sizeof(_entries[6].title), "Galatea");
    snprintf(_entries[6].author, sizeof(_entries[6].author), "Emily Short");
    _entries[6].sizeBytes = 410000;
    _entries[6].hasMetadata = true;
    _entries[6].hasSave = true;

    snprintf(_entries[7].title, sizeof(_entries[7].title), "80 Days");
    snprintf(_entries[7].author, sizeof(_entries[7].author), "inkle");
    _entries[7].sizeBytes = 5500000;
    _entries[7].hasMetadata = true;
    _entries[7].hasSave = false;
  }
};

void test_library_screenshot(void) {
  ensure_test_story_media();

  TestDisplay display;
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();

  TestLibrary library(display, input, widget, nullptr /*frontlight*/, settings);
  library.run();

  saveBMP("test/golden/test_library.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

// ── Library list capacity (runtime-sized, per-target cap) ───────────────────

class TestLibraryProbe : public Library {
public:
  TestLibraryProbe(IDisplay &display, IInput &input, BatteryWidget &battery,
                   IFrontlight *frontlight, AppSettings &settings,
                   int fill = 0)
      : Library(display, input, battery, frontlight, settings), _fill(fill) {}

  int capacity() const { return _capacity; }
  int count() const { return _numEntries; }
  bool truncated() const { return _listTruncated; }
  const char *titleAt(int i) const { return _entries[i].title; }

  void setTitles(const char *const *titles, int n) {
    clearEntries();
    for (int i = 0; i < n && i < _capacity; i++) {
      snprintf(_entries[i].title, sizeof(_entries[i].title), "%s", titles[i]);
    }
    _numEntries = n < _capacity ? n : _capacity;
  }
  void sort() { sortEntries(); }

protected:
  // Fill the list with _fill stories (capped at the capacity), like a scan
  // that runs out of room, then finish the scan as the real one does.
  void scanSD() override {
    clearEntries();
    _numEntries = 0;
    for (int i = 0; i < _fill && _numEntries < _capacity; i++) {
      StoryEntry &e = _entries[_numEntries++];
      snprintf(e.title, sizeof(e.title), "Story %04d", _fill - i);
      snprintf(e.author, sizeof(e.author), "Author %d", i % 7);
      e.sizeBytes = 100000 + i;
      e.hasMetadata = true;
    }
    // Same rule as scanSD(): full only if a story did not fit.
    _listTruncated = _fill > _capacity;
    finishScan();
  }

private:
  int _fill;
};

void test_library_capacity(void) {
  TestDisplay display;
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();

  TestLibraryProbe library(display, input, widget, nullptr, settings);
  TEST_ASSERT_TRUE(library.capacity() >= 32);
  TEST_ASSERT_TRUE(library.capacity() <= EENK_MAX_STORIES_CAP);
  // On the desktop build nothing limits the heap: the full cap is used.
  TEST_ASSERT_EQUAL(EENK_MAX_STORIES_CAP, library.capacity());
}

void test_library_sort_case_insensitive(void) {
  TestDisplay display;
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();

  TestLibraryProbe library(display, input, widget, nullptr, settings);
  const char *titles[] = {"zork", "Anchorhead", "loup solitaire 10",
                          "Loup Solitaire 1", "anchorhead II", "Milly"};
  library.setTitles(titles, 6);
  library.sort();
  TEST_ASSERT_EQUAL_STRING("Anchorhead", library.titleAt(0));
  TEST_ASSERT_EQUAL_STRING("anchorhead II", library.titleAt(1));
  TEST_ASSERT_EQUAL_STRING("Loup Solitaire 1", library.titleAt(2));
  TEST_ASSERT_EQUAL_STRING("loup solitaire 10", library.titleAt(3));
  TEST_ASSERT_EQUAL_STRING("Milly", library.titleAt(4));
  TEST_ASSERT_EQUAL_STRING("zork", library.titleAt(5));
}

void test_library_full_screenshot(void) {
  TestDisplay display;
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();

  // One story more than fits: the list is full and says so in the header.
  TestLibraryProbe library(display, input, widget, nullptr, settings,
                           EENK_MAX_STORIES_CAP + 1);
  library.run();
  TEST_ASSERT_TRUE(library.truncated());
  TEST_ASSERT_EQUAL(library.capacity(), library.count());
  TEST_ASSERT_EQUAL_STRING("Story 0002", library.titleAt(0)); // sorted

  saveBMP("test/golden/test_library_full.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
}

void test_library_exact_capacity_not_full(void) {
  TestDisplay display;
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();

  // Exactly as many stories as slots, none skipped: not "full".
  TestLibraryProbe library(display, input, widget, nullptr, settings,
                           EENK_MAX_STORIES_CAP);
  library.run();
  TEST_ASSERT_EQUAL(library.capacity(), library.count());
  TEST_ASSERT_FALSE(library.truncated());
}

void test_library_full_fr_screenshot(void) {
  TestDisplay display;
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();

  // French header must keep the count visible (HeaderWidget truncation).
  I18n::setLanguage(I18n::Language::FR);
  {
    TestLibraryProbe library(display, input, widget, nullptr, settings,
                             EENK_MAX_STORIES_CAP + 1);
    library.run();
    TEST_ASSERT_TRUE(library.truncated());
    saveBMP("test/golden/test_library_full_fr.bmp",
            display.eink.getFrameBuffer(), display.getWidth(),
            display.getHeight());
  }
  I18n::setLanguage(I18n::Language::EN);
}

class TestLibraryWithEpub : public Library {
public:
  TestLibraryWithEpub(IDisplay &display, IInput &input, BatteryWidget &battery,
                      IFrontlight *frontlight, AppSettings &settings)
      : Library(display, input, battery, frontlight, settings) {}

protected:
  void scanSD() override {
    clearEntries();
    _numEntries = 8;

    snprintf(_entries[0].title, sizeof(_entries[0].title),
             "The Hitchhiker's Guide");
    snprintf(_entries[0].author, sizeof(_entries[0].author), "Douglas Adams");
    snprintf(_entries[0].path, sizeof(_entries[0].path),
             "test/story/story.bin");
    _entries[0].sizeBytes = 1500000;
    _entries[0].hasMetadata = true;
    _entries[0].hasSave = true;
    _entries[0].isCurrentlyLoaded = true;
    _entries[0].contentType = StoryEntry::ContentType::INK_STORY;
    parseThumbMetadata(_entries[0]);

    snprintf(_entries[1].title, sizeof(_entries[1].title),
             "Dr Jekyll and Mr Hyde");
    snprintf(_entries[1].author, sizeof(_entries[1].author), "R. L. Stevenson");
    snprintf(_entries[1].path, sizeof(_entries[1].path),
             "test/the-strange-case-of-dr-jekyll-and-mr-hyde.epub");
    _entries[1].sizeBytes = 145000;
    _entries[1].hasMetadata = false;
    _entries[1].hasSave = false;
    _entries[1].isCurrentlyLoaded = false;
    _entries[1].contentType = StoryEntry::ContentType::EPUB_BOOK;
    parseEpubThumbCache(_entries[1]);

    snprintf(_entries[2].title, sizeof(_entries[2].title), "Anchorhead");
    snprintf(_entries[2].author, sizeof(_entries[2].author), "Michael Gentry");
    _entries[2].sizeBytes = 800000;
    _entries[2].hasMetadata = true;
    _entries[2].hasSave = true;
    _entries[2].contentType = StoryEntry::ContentType::INK_STORY;

    snprintf(_entries[3].title, sizeof(_entries[3].title),
             "A Mind Forever Voyaging");
    snprintf(_entries[3].author, sizeof(_entries[3].author), "Steve Meretzky");
    _entries[3].sizeBytes = 250000;
    _entries[3].hasMetadata = true;
    _entries[3].hasSave = false;
    _entries[3].contentType = StoryEntry::ContentType::INK_STORY;

    snprintf(_entries[4].title, sizeof(_entries[4].title), "Spider and Web");
    snprintf(_entries[4].author, sizeof(_entries[4].author), "Andrew Plotkin");
    _entries[4].sizeBytes = 320000;
    _entries[4].hasMetadata = true;
    _entries[4].hasSave = true;
    _entries[4].contentType = StoryEntry::ContentType::INK_STORY;

    snprintf(_entries[5].title, sizeof(_entries[5].title), "Photopia");
    snprintf(_entries[5].author, sizeof(_entries[5].author), "Adam Cadre");
    _entries[5].sizeBytes = 150000;
    _entries[5].hasMetadata = true;
    _entries[5].hasSave = false;
    _entries[5].contentType = StoryEntry::ContentType::INK_STORY;

    snprintf(_entries[6].title, sizeof(_entries[6].title), "Galatea");
    snprintf(_entries[6].author, sizeof(_entries[6].author), "Emily Short");
    _entries[6].sizeBytes = 410000;
    _entries[6].hasMetadata = true;
    _entries[6].hasSave = true;
    _entries[6].contentType = StoryEntry::ContentType::INK_STORY;

    snprintf(_entries[7].title, sizeof(_entries[7].title), "80 Days");
    snprintf(_entries[7].author, sizeof(_entries[7].author), "inkle");
    _entries[7].sizeBytes = 5500000;
    _entries[7].hasMetadata = true;
    _entries[7].hasSave = false;
    _entries[7].contentType = StoryEntry::ContentType::INK_STORY;
  }
};

void test_library_with_epub(void) {
  ensure_test_story_media();

  TestDisplay display;
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();

  {
    BookEngine engine(display, input);
    engine.applySettings(settings);
    engine.loadBook("test/the-strange-case-of-dr-jekyll-and-mr-hyde.epub");
    engine.update(); // Generates thumb.bin
  }

  TestLibraryWithEpub library(display, input, widget, nullptr /*frontlight*/,
                              settings);
  library.run();

  saveBMP("test/golden/test_library_with_epub.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_settings_view_screenshot(void) {
  TestDisplay display;
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();

  SettingsView view(display, input, widget, nullptr /*frontlight*/, settings);
  view.run();

  saveBMP("test/golden/test_settings_view.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_fonts_screenshot(void) {
  TestDisplay display;
  display.clear();

  int y = 40;

  display.renderer.drawText(10, 20, y, "UI Normal 12: The quick brown fox");
  y += display.renderer.getLineHeight(10) + 8;

  display.renderer.drawText(11, 20, y, "UI Bold 12: jumps over the lazy dog");
  y += display.renderer.getLineHeight(11) + 8;

  display.renderer.drawText(
      20, 20, y, "UI Small 10: Sphynx of black quartz, judge my vow");
  y += display.renderer.getLineHeight(20) + 16;

  // Sans Medium
  display.renderer.drawText(50, 20, y,
                            "Sans M Regular: The quick brown fox jumps", true,
                            EpdFontFamily::REGULAR);
  y += display.renderer.getLineHeight(50) + 6;

  display.renderer.drawText(50, 20, y,
                            "Sans M Italic: The quick brown fox jumps", true,
                            EpdFontFamily::ITALIC);
  y += display.renderer.getLineHeight(50) + 6;

  display.renderer.drawText(50, 20, y, "Sans M Bold: The quick brown fox jumps",
                            true, EpdFontFamily::BOLD);
  y += display.renderer.getLineHeight(50) + 16;

  // Literata Serif Medium
  display.renderer.drawText(70, 20, y,
                            "Literata M Regular: The quick brown fox jumps",
                            true, EpdFontFamily::REGULAR);
  y += display.renderer.getLineHeight(70) + 6;

  display.renderer.drawText(70, 20, y,
                            "Literata M Italic: The quick brown fox jumps",
                            true, EpdFontFamily::ITALIC);
  y += display.renderer.getLineHeight(70) + 6;

  display.renderer.drawText(70, 20, y,
                            "Literata M Bold: The quick brown fox jumps", true,
                            EpdFontFamily::BOLD);
  y += display.renderer.getLineHeight(70) + 16;

  // Rich HTML & MD with Literata
  auto runs1 = InkRichTextParser::parse(
      "Literata HTML: <i>Italic</i>, <b>Bold</b>, <b><i>Both</i></b>!");
  auto blocks1 = display.renderer.wrapRichText(70, runs1, 440, 10);
  for (const auto &b : blocks1) {
    display.renderer.drawRichText(70, 20, y, b);
    y += display.renderer.getLineHeight(70);
  }
  y += 6;

  auto runs2 =
      InkRichTextParser::parse("Literata MD: *Italic*, **Bold**, **_Both_**!");
  auto blocks2 = display.renderer.wrapRichText(70, runs2, 440, 10);
  for (const auto &b : blocks2) {
    display.renderer.drawRichText(70, 20, y, b);
    y += display.renderer.getLineHeight(70);
  }
  y += 10;

  // Choice rich text (UI 12)
  auto runs3 =
      InkRichTextParser::parse("Choice UI: *Italic*, **Bold**, **_Both_**!");
  auto blocks3 = display.renderer.wrapRichText(10, runs3, 440, 10);
  for (const auto &b : blocks3) {
    display.renderer.drawRichText(10, 20, y, b);
    y += display.renderer.getLineHeight(10);
  }

  saveBMP("test/golden/test_fonts.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_external_fonts_screenshot(void) {
  TestDisplay display;
  display.clear();

  StreamingEpdFontFamily fam;
  const char *dirs[] = {"test/fonts", "sd_fonts", nullptr};
  TEST_ASSERT_TRUE(fam.load("orbitron", dirs));

  int y = 50;

  EpdFont r(fam.getData(EpdFontFamily::REGULAR));
  EpdFont b(fam.getData(EpdFontFamily::BOLD));
  EpdFont i(fam.getData(EpdFontFamily::ITALIC));
  EpdFont bi(fam.getData(EpdFontFamily::BOLD_ITALIC));
  EpdFontFamily sysFam(&r, &b, &i, &bi);

  display.renderer.insertFont(100, sysFam);
  display.renderer.removeStreamingFont(100);
  if (fam.hasStyle(EpdFontFamily::REGULAR))
    display.renderer.setStreamingFont(100, EpdFontFamily::REGULAR,
                                      fam.slot(EpdFontFamily::REGULAR));
  if (fam.hasStyle(EpdFontFamily::BOLD))
    display.renderer.setStreamingFont(100, EpdFontFamily::BOLD,
                                      fam.slot(EpdFontFamily::BOLD));
  if (fam.hasStyle(EpdFontFamily::ITALIC))
    display.renderer.setStreamingFont(100, EpdFontFamily::ITALIC,
                                      fam.slot(EpdFontFamily::ITALIC));
  if (fam.hasStyle(EpdFontFamily::BOLD_ITALIC))
    display.renderer.setStreamingFont(100, EpdFontFamily::BOLD_ITALIC,
                                      fam.slot(EpdFontFamily::BOLD_ITALIC));

  display.renderer.drawText(100, 20, y, "External Font (Orbitron):", true,
                            EpdFontFamily::REGULAR);
  y += display.renderer.getLineHeight(100) + 10;

  if (fam.hasStyle(EpdFontFamily::BOLD)) {
    display.renderer.drawText(100, 20, y, "Hello World from SD card!", true,
                              EpdFontFamily::BOLD);
  }

  saveBMP("test/golden/test_external_fonts.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_modal_dialog_screenshot(void) {
  TestDisplay display;
  MockInput input;
  SystemUI ui(display);

  display.clear();
  display.renderer.drawText(10, 50, 100, "Background text...");

  ui.showConfirmDialog(input, "Confirm Action",
                       "Are you sure you want to exit the current story?");

  saveBMP("test/golden/test_modal_dialog.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_modal_dialog_long_text_screenshot(void) {
  TestDisplay display;
  MockInput input;
  SystemUI ui(display);

  display.clear();
  display.renderer.drawText(10, 50, 100, "Background text...");

  ui.showConfirmDialog(
      input, nullptr,
      "Formatting the SD card will erase all saved story data, custom fonts, "
      "and user preferences. This action cannot be undone.");

  saveBMP("test/golden/test_modal_dialog_long.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_loading_widget_screenshot(void) {
  TestDisplay display;
  SystemUI ui(display);

  ui.showLoading("Loading Story...", 0.65f);

  saveBMP("test/golden/test_loading_widget.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_error_widget_screenshot(void) {
  TestDisplay display;
  SystemUI ui(display);

  ui.showMessage(
      "Failed to load story",
      "The story file is corrupted or could not be found.\nPlease try "
      "re-flashing the device or formatting the SD card.");

  saveBMP("test/golden/test_error_widget.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_sleep_cover_screenshot(void) {
  TestDisplay display;
  SystemUI ui(display);

  ui.showSleepCover("Zzzzz...", "Sleep mode");

  saveBMP("test/golden/test_sleep_cover.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_sleep_cover_image_screenshot(void) {
  ensure_test_story_media();

  TestDisplay display;
  SystemUI ui(display);

  BootManager::setStoryPath("test/story/story.bin");

  ui.showSleepCover("Zzzzz...", "Sleep mode");

  saveBMP("test/golden/test_sleep_cover_image.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());

  TEST_ASSERT_EQUAL(1, 1);
}

void test_story_player_screenshot(void) {
  TestDisplay display;
  display.clear();

  int y = 50;
  display.renderer.drawText(50, 20, y, "You wake up in a dark room.", true,
                            EpdFontFamily::REGULAR);
  y += display.renderer.getLineHeight(50) + 10;
  display.renderer.drawText(50, 20, y, "The air is cold.", true,
                            EpdFontFamily::REGULAR);
  y += display.renderer.getLineHeight(50) + 20;

  display.renderer.drawText(50, 20, y, "What do you do?", true,
                            EpdFontFamily::BOLD);
  y += display.renderer.getLineHeight(50) + 30;

  int choiceFont = 10;
  int iconSize = 10;
  display.renderer.drawText(choiceFont, 40, y, "1. Look around", true);
  y += display.renderer.getLineHeight(choiceFont) + 10;
  display.renderer.fillRect(
      20, y - 2, 440, display.renderer.getLineHeight(choiceFont) + 4, true);
  display.renderer.drawTriangleIcon(
      24, y + (display.renderer.getLineHeight(choiceFont) - iconSize) / 2,
      iconSize, false);
  display.renderer.drawText(choiceFont, 40, y, "2. Go back to sleep", false);
  y += display.renderer.getLineHeight(choiceFont) + 10;
  display.renderer.drawText(choiceFont, 40, y, "3. Yell for help", true);

  FooterWidget footer;
  footer.btnBack = {true, "Menu", "Power"};
  footer.btnConfirm = {true, "Select", "Confirm"};
  footer.btnPrev = {true, "Up", "Prev"};
  footer.btnNext = {true, "Down", "Next"};
  footer.render(&display.renderer, display.getWidth(), display.getHeight());

  saveBMP("test/golden/test_story_player.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_epub_page_render(void) {
  TestDisplay display;
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();

  BookEngine engine(display, input);
  engine.setBatteryWidget(&widget);
  engine.applySettings(settings);

  const char *epubPath = "test/the-strange-case-of-dr-jekyll-and-mr-hyde.epub";
  bool loaded = engine.loadBook(epubPath);
  TEST_ASSERT_TRUE_MESSAGE(loaded, "Failed to load test EPUB");

  // Call update to render the first page
  engine.update();

  saveBMP("test/golden/test_epub_page_render.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_epub_page_2_render(void) {
  TestDisplay display;
  QueueMockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();

  BookEngine engine(display, input);
  engine.setBatteryWidget(&widget);
  engine.applySettings(settings);

  const char *epubPath = "test/the-strange-case-of-dr-jekyll-and-mr-hyde.epub";
  bool loaded = engine.loadBook(epubPath);
  TEST_ASSERT_TRUE_MESSAGE(loaded, "Failed to load test EPUB");

  // First page render (cover)
  engine.update();

  // Advance to page 2 (text page)
  input.push(ButtonEvent::DOWN);
  engine.update();

  saveBMP("test/golden/test_epub_page_2_render.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_epub_exit_modal_render(void) {
  TestDisplay display;
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();

  BookEngine engine(display, input);
  engine.setBatteryWidget(&widget);
  engine.applySettings(settings);

  const char *epubPath = "test/the-strange-case-of-dr-jekyll-and-mr-hyde.epub";
  bool loaded = engine.loadBook(epubPath);
  TEST_ASSERT_TRUE_MESSAGE(loaded, "Failed to load test EPUB");

  // First page render (cover)
  engine.update();

  // Show exit modal with progress percentage and battery widget
  char progressStr[32];
  snprintf(progressStr, sizeof(progressStr), "%d%%",
           engine.getProgressPercentage());
  ModalDialogWidget::show(display, input, &widget, "Exit Reader",
                          "Do you want to exit to the menu?", progressStr);

  saveBMP("test/golden/test_epub_exit_modal.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_epub_toc_modal_render(void) {
  TestDisplay display;
  QueueMockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();
  settings.touchChoicesEnabled = false; // X4 non-touch: 10 items per page

  BookEngine engine(display, input);
  engine.setBatteryWidget(&widget);
  engine.applySettings(settings);

  const char *epubPath = "test/the-strange-case-of-dr-jekyll-and-mr-hyde.epub";
  bool loaded = engine.loadBook(epubPath);
  TEST_ASSERT_TRUE_MESSAGE(loaded, "Failed to load test EPUB");

  // First page render (cover)
  engine.update();

  // Advance to page 2 (chapter text: Titlepage)
  input.push(ButtonEvent::DOWN);
  engine.update();

  // Queue QUIT so the TOC modal exits after rendering
  input.push(ButtonEvent::QUIT);
  engine.showTableOfContents();

  saveBMP("test/golden/test_epub_toc_modal.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_epub_toc_modal_x4pro_render(void) {
  TestDisplay display;
  QueueMockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();
  settings.touchChoicesEnabled = true; // X4 Pro touch: 8 items per page, 64px touch targets

  BookEngine engine(display, input);
  engine.setBatteryWidget(&widget);
  engine.applySettings(settings);

  const char *epubPath = "test/the-strange-case-of-dr-jekyll-and-mr-hyde.epub";
  bool loaded = engine.loadBook(epubPath);
  TEST_ASSERT_TRUE_MESSAGE(loaded, "Failed to load test EPUB");

  // First page render (cover)
  engine.update();

  // Advance to page 2 (chapter text: Titlepage)
  input.push(ButtonEvent::DOWN);
  engine.update();

  // Queue QUIT so the TOC modal exits after rendering
  input.push(ButtonEvent::QUIT);
  engine.showTableOfContents();

  saveBMP("test/golden/test_epub_toc_modal_x4pro.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_chapter_header_long_title_ellipsizing(void) {
  TestDisplay display;
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();

  BookEngine engine(display, input);
  engine.setBatteryWidget(&widget);
  engine.applySettings(settings);

  // Directly verify HeaderWidget truncation with long title and progress suffix
  char testTitle[160] = "THE VERY LONG STRANGE CASE OF DR. HENRY JEKYLL AND MR. EDWARD HYDE - P. 1/14 (85%)";
  HeaderWidget header(display, widget);
  header.render(testTitle, NeuStyle::FONT_HEADING);

  // Load Jekyll & Hyde and verify chapter header contains progress
  const char *epubPath = "test/the-strange-case-of-dr-jekyll-and-mr-hyde.epub";
  TEST_ASSERT_TRUE(engine.loadBook(epubPath));
  char headerBuf[128] = {0};
  engine.getChapterHeaderString(headerBuf, sizeof(headerBuf));
  TEST_ASSERT_NOT_NULL(strstr(headerBuf, "%"));
}

void test_epub_toc_and_reader_menu(void) {
  TestDisplay display;
  QueueMockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();

  BookEngine engine(display, input);
  engine.setBatteryWidget(&widget);
  engine.applySettings(settings);

  const char *epubPath = "test/the-strange-case-of-dr-jekyll-and-mr-hyde.epub";
  TEST_ASSERT_TRUE(engine.loadBook(epubPath));
  engine.update(); // render cover

  // Push BACK -> opens reader menu. Select "Resume" (item 2) by pressing DOWN, DOWN, CONFIRM
  input.push(ButtonEvent::BACK);
  input.push(ButtonEvent::DOWN);
  input.push(ButtonEvent::DOWN);
  input.push(ButtonEvent::CONFIRM);
  engine.update();
  TEST_ASSERT_FALSE(engine.isDone());

  // Test opening TOC: BACK -> CONFIRM (item 0: TOC) -> DOWN (next chapter) -> CONFIRM
  input.push(ButtonEvent::BACK);
  input.push(ButtonEvent::CONFIRM); // Open TOC
  input.push(ButtonEvent::DOWN);    // Move down one item
  input.push(ButtonEvent::CONFIRM); // Select chapter
  engine.update();
  TEST_ASSERT_FALSE(engine.isDone());
}

void test_gnk_epub_open(void) {
  const char *epubPath = "stories/gnk.epub";
  if (access(epubPath, F_OK) != 0) {
    TEST_IGNORE_MESSAGE("stories/gnk.epub not present locally");
    return;
  }
  TestDisplay display;
  MockInput input;
  BookEngine engine(display, input);
  bool loaded = engine.loadBook(epubPath);
  TEST_ASSERT_TRUE_MESSAGE(loaded, "Failed to load gnk.epub");
}

void test_epub_bookmark_resume(void) {
  TestDisplay display1;
  QueueMockInput input1;
  AppSettings settings = AppSettings::defaults();

  const char *epubPath = "test/the-strange-case-of-dr-jekyll-and-mr-hyde.epub";

  // Step 1: Open book and navigate to page 2 (chapter text)
  {
    BookEngine engine1(display1, input1);
    engine1.applySettings(settings);
    TEST_ASSERT_TRUE(engine1.loadBook(epubPath));
    engine1.update(); // Page 1 (cover)

    input1.push(ButtonEvent::DOWN);
    engine1.update(); // Advance to Page 2

    // Wait past debounce
    delay(350);

    // Save progress on sleep
    input1.push(ButtonEvent::SLEEP);
    engine1.update();
    TEST_ASSERT_TRUE(engine1.shouldSleep());
  }

  // Step 2: Open book again in a new engine instance, verify it resumes at page
  // 2
  {
    TestDisplay display2;
    MockInput input2;
    BookEngine engine2(display2, input2);
    engine2.applySettings(settings);
    TEST_ASSERT_TRUE(engine2.loadBook(epubPath));
    engine2.update();

    // Verify progress is preserved past cover (progress > 0)
    int pct = engine2.getProgressPercentage();
    TEST_ASSERT_TRUE_MESSAGE(pct > 0,
                             "Expected progress percentage > 0 on resume");
  }

  // Clean up test save file
  remove(".eenk_saves/the-strange-case-of-dr-jekyll-and-mr-hyde.sav");
}

void test_epub_framebuffer_cache(void) {
  TestDisplay display;
  MockInput input;
  AppSettings settings = AppSettings::defaults();

  const char *epubPath = "test/the-strange-case-of-dr-jekyll-and-mr-hyde.epub";

  // Step 1: Render cover page (creates framebuffer cache and thumb.bin)
  {
    BookEngine engine(display, input);
    engine.applySettings(settings);
    TEST_ASSERT_TRUE(engine.loadBook(epubPath));
    engine.update(); // Render cover
  }

  // Step 2: Verify thumbnail exists
  char thumbPath[256];
  TEST_ASSERT_TRUE(
      BookEngine::getCoverThumbPath(epubPath, thumbPath, sizeof(thumbPath)));
  FILE *fThumb = fopen(thumbPath, "rb");
  TEST_ASSERT_NOT_NULL_MESSAGE(fThumb, "Cover thumbnail file was not created");
  if (fThumb) {
    uint16_t w = 0, h = 0;
    uint32_t res = 0;
    TEST_ASSERT_EQUAL(1, fread(&w, 2, 1, fThumb));
    TEST_ASSERT_EQUAL(1, fread(&h, 2, 1, fThumb));
    TEST_ASSERT_EQUAL(1, fread(&res, 4, 1, fThumb));
    TEST_ASSERT_TRUE(w > 0 && w <= 152);
    TEST_ASSERT_TRUE(h > 0 && h <= 152);
    fclose(fThumb);
  }

  // Step 3: Re-render with a second engine - should hit cache
  {
    TestDisplay display2;
    MockInput input2;
    BookEngine engine2(display2, input2);
    engine2.applySettings(settings);
    TEST_ASSERT_TRUE(engine2.loadBook(epubPath));
    engine2.update(); // Hits cached framebuffer

    // Check framebuffer matches
    TEST_ASSERT_EQUAL_UINT8_ARRAY(display.eink.getFrameBuffer(),
                                  display2.eink.getFrameBuffer(),
                                  800 * 480 / 8);
  }
}

void test_epub_touch_disabled_navigation(void) {
  TestDisplay display;
  QueueMockInput input;
  AppSettings settings = AppSettings::defaults();
  settings.touchScrollEnabled = false; // Disable touch navigation

  BookEngine engine(display, input);
  engine.applySettings(settings);

  const char *epubPath = "test/the-strange-case-of-dr-jekyll-and-mr-hyde.epub";
  TEST_ASSERT_TRUE(engine.loadBook(epubPath));
  engine.update(); // Page 1 (cover)

  // Simulate a touch tap on the right side of the screen
  input.pushTap(400, 400);
  engine.update();

  // Progress should still be 0 because touch is disabled
  TEST_ASSERT_EQUAL(0, engine.getProgressPercentage());

  // Now press physical DOWN button -> should advance
  delay(350);
  input.push(ButtonEvent::DOWN);
  engine.update();

  // Should have advanced to page 2 (progress > 0)
  TEST_ASSERT_TRUE(engine.getProgressPercentage() > 0);
}

void test_choice_states_screenshot(void) {
  TestDisplay display;
  display.clear();

  int marginX = 24;
  int width = display.getWidth();
  int narrativeWidth = width - (2 * marginX);
  int indicatorWidth = 24;

  int y = 45;
  int narrativeFont = 50; // Sans Medium

  // Narrative paragraphs with proper rich-text wrapping
  auto narrativeRuns = InkRichTextParser::parse(
      "You stand at the threshold of the forgotten vault. A cold whisper "
      "echoes from the darkness below, asking what path you will choose.");
  auto narrativeBlocks = display.renderer.wrapRichText(
      narrativeFont, narrativeRuns, narrativeWidth, 10);
  for (const auto &b : narrativeBlocks) {
    display.renderer.drawRichText(narrativeFont, marginX, y, b);
    y += display.renderer.getLineHeight(narrativeFont);
  }
  y += 15;

  // Separator divider
  display.renderer.fillRect(marginX, y, narrativeWidth, 2, true);
  y += 20;

  int choiceFont = 10; // UI 12
  int choiceLineHeight = display.renderer.getLineHeight(choiceFont);
  int choicePadding = choiceLineHeight / 3;
  int choiceContentWidth = narrativeWidth - indicatorWidth;

  auto drawChoiceItem = [&](const char *text, bool focused) {
    auto runs = InkRichTextParser::parse(text);
    auto blocks =
        display.renderer.wrapRichText(choiceFont, runs, choiceContentWidth, 10);
    int numLines = std::max((size_t)1, blocks.size());
    int textHeight = numLines * choiceLineHeight;
    // Button mode: 4px top + 4px bottom padding (8px total)
    int blockHeight = textHeight + 8;
    int verticalOffset = 4;

    if (focused) {
      display.renderer.fillRect(marginX - 4, y, narrativeWidth + 8, blockHeight,
                                true);
    }

    bool textBlack = !focused;
    int iconSize = 10;
    int iconX = marginX + 4;
    int textY = y + verticalOffset;
    for (size_t i = 0; i < blocks.size(); ++i) {
      if (i == 0 && focused) {
        display.renderer.drawTriangleIcon(
            iconX, textY + (choiceLineHeight - iconSize) / 2, iconSize,
            textBlack);
      }
      display.renderer.drawRichText(choiceFont, marginX + indicatorWidth, textY,
                                    blocks[i], textBlack);
      textY += choiceLineHeight;
    }
    y += blockHeight + choicePadding;
  };

  drawChoiceItem("Examine the runes on the archway", false);
  drawChoiceItem("Step forward with your **drawn blade**", false);
  drawChoiceItem("Turn back and <i>seal the heavy gate</i>", true);
  drawChoiceItem("Search the stone walls for hidden mechanisms", false);

  FooterWidget footer;
  footer.btnBack = {true, "Menu", "Back"};
  footer.btnConfirm = {true, "Select", "Confirm"};
  footer.btnPrev = {true, "Up", "Prev"};
  footer.btnNext = {true, "Down", "Next"};
  footer.render(&display.renderer, display.getWidth(), display.getHeight());

  saveBMP("test/golden/test_choices.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_choice_states_touch_screenshot(void) {
  TestDisplay display;
  display.clear();

  int marginX = 24;
  int width = display.getWidth();
  int narrativeWidth = width - (2 * marginX);
  int indicatorWidth = 24;

  int y = 45;
  int narrativeFont = 50; // Sans Medium

  auto narrativeRuns = InkRichTextParser::parse(
      "You stand at the threshold of the forgotten vault. A cold whisper "
      "echoes from the darkness below, asking what path you will choose.");
  auto narrativeBlocks = display.renderer.wrapRichText(
      narrativeFont, narrativeRuns, narrativeWidth, 10);
  for (const auto &b : narrativeBlocks) {
    display.renderer.drawRichText(narrativeFont, marginX, y, b);
    y += display.renderer.getLineHeight(narrativeFont);
  }
  y += 15;

  // Separator divider
  display.renderer.fillRect(marginX, y, narrativeWidth, 2, true);
  y += 20;

  int choiceFont = 10; // UI 12
  int choiceLineHeight = display.renderer.getLineHeight(choiceFont);
  int choicePadding = choiceLineHeight / 3;
  int choiceContentWidth = narrativeWidth - indicatorWidth;

  auto drawChoiceItem = [&](const char *text, bool focused) {
    auto runs = InkRichTextParser::parse(text);
    auto blocks =
        display.renderer.wrapRichText(choiceFont, runs, choiceContentWidth, 10);
    int numLines = std::max((size_t)1, blocks.size());
    int textHeight = numLines * choiceLineHeight;
    // Touch mode: 64px min-height
    int blockHeight = std::max(64, textHeight);
    int verticalOffset = (blockHeight - textHeight) / 2;

    if (focused) {
      display.renderer.fillRect(marginX - 4, y, narrativeWidth + 8, blockHeight,
                                true);
    }

    bool textBlack = !focused;
    int iconSize = 10;
    int iconX = marginX + 4;
    int textY = y + verticalOffset;
    for (size_t i = 0; i < blocks.size(); ++i) {
      if (i == 0 && focused) {
        display.renderer.drawTriangleIcon(
            iconX, textY + (choiceLineHeight - iconSize) / 2, iconSize,
            textBlack);
      }
      display.renderer.drawRichText(choiceFont, marginX + indicatorWidth, textY,
                                    blocks[i], textBlack);
      textY += choiceLineHeight;
    }
    y += blockHeight + choicePadding;
  };

  drawChoiceItem("Examine the runes on the archway", true);
  drawChoiceItem("Step forward with your **drawn blade**", false);
  drawChoiceItem("Turn back and <i>seal the heavy gate</i>", false);

  FooterWidget footer;
  footer.btnBack = {true, "Menu", "Back"};
  footer.btnConfirm = {true, "Select", "Confirm"};
  footer.btnPrev = {true, "Up", "Prev"};
  footer.btnNext = {true, "Down", "Next"};
  footer.render(&display.renderer, display.getWidth(), display.getHeight());

  saveBMP("test/golden/test_choices_touch.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

class MockFrontlight : public IFrontlight {
public:
  MockFrontlight() = default;
  ~MockFrontlight() override = default;

  void on() override {}
  void off() override {}
  void setBrightness(uint8_t percent) override {}
  void setColorTemperature(uint8_t percent) override {}
  uint8_t getBrightness() const override { return 66; }
  uint8_t getColorTemperature() const override { return 33; }
};

void test_quick_menu_screenshot(void) {
  TestDisplay display;
  MockInput input;
  AppSettings settings = AppSettings::defaults();
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  QuickMenuWidget ui(display, input, widget, nullptr /*frontlight*/, settings);

  display.clear();
  display.renderer.drawText(10, 50, 600, "Background text...", true);

  ui.show();

  saveBMP("test/golden/test_quick_menu.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());

  TEST_ASSERT_EQUAL(1, 1);
}

void test_quick_menu_disabled_choices_screenshot(void) {
  TestDisplay display;
  MockInput input;
  AppSettings settings = AppSettings::defaults();
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  QuickMenuWidget ui(display, input, widget, nullptr /*frontlight*/, settings,
                     /*choicesEnabled=*/false);

  display.clear();
  display.renderer.drawText(10, 50, 600, "Background text...", true);

  ui.show();

  saveBMP("test/golden/test_quick_menu_book_mode.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());

  TEST_ASSERT_EQUAL(1, 1);
}

// ── StreamingEpdFontFamily tests ───────────────────────────────────────────

// Writes a minimal valid .epdfont file (zero glyphs/intervals/bitmap) for
// testing. Layout matches EpdFontLoader::FileHeader + FileMetrics exactly.
static bool writeDummyEpdfont(const char *path, bool is2bit = false) {
  FILE *f = fopen(path, "wb");
  if (!f)
    return false;

  // FileHeader: magic(4) version(2) flags(2) reserved(8) = 16 bytes
  uint32_t magic = 0x46445045u; // 'E','P','D','F' little-endian
  uint16_t version = 1;
  uint16_t flags = is2bit ? 0x0001u : 0x0000u;
  uint8_t reserved[8] = {0};

  fwrite(&magic, 1, 4, f);
  fwrite(&version, 1, 2, f);
  fwrite(&flags, 1, 2, f);
  fwrite(reserved, 1, 8, f);

  // FileMetrics: advanceY(1) padding(1) ascender(int16) descender(int16)
  //              intervalCount(uint32) glyphCount(uint32) bitmapSize(uint32) =
  //              14 bytes
  uint8_t advanceY = 16;
  uint8_t padding = 0;
  int16_t ascender = 12;
  int16_t descender = -4;
  uint32_t intervalCount = 0;
  uint32_t glyphCount = 0;
  uint32_t bitmapSize = 0;

  fwrite(&advanceY, 1, 1, f);
  fwrite(&padding, 1, 1, f);
  fwrite(&ascender, 1, 2, f);
  fwrite(&descender, 1, 2, f);
  fwrite(&intervalCount, 1, 4, f);
  fwrite(&glyphCount, 1, 4, f);
  fwrite(&bitmapSize, 1, 4, f);

  fclose(f);
  return true;
}

void test_streaming_epd_font_family_load_plain(void) {
  // Single file <stem>.epdfont should be treated as the regular variant
  const char *path = "/tmp/test_font.epdfont";
  TEST_ASSERT_TRUE(writeDummyEpdfont(path));

  StreamingEpdFontFamily fam;
  const char *dirs[] = {"/tmp", nullptr};
  TEST_ASSERT_TRUE(fam.load("test_font", dirs));
  TEST_ASSERT_TRUE(fam.isLoaded());
  TEST_ASSERT_TRUE(fam.hasStyle(EpdFontFamily::REGULAR));
  TEST_ASSERT_FALSE(fam.hasStyle(EpdFontFamily::BOLD));
  TEST_ASSERT_FALSE(fam.hasStyle(EpdFontFamily::ITALIC));
  TEST_ASSERT_FALSE(fam.hasStyle(EpdFontFamily::BOLD_ITALIC));
  TEST_ASSERT_NOT_NULL(fam.getData(EpdFontFamily::REGULAR));
  remove(path);
}

void test_streaming_epd_font_family_load_regular_suffix(void) {
  // <stem>-regular.epdfont should be preferred over <stem>.epdfont
  const char *path = "/tmp/myfont-regular.epdfont";
  const char *plain = "/tmp/myfont.epdfont";
  TEST_ASSERT_TRUE(writeDummyEpdfont(path));
  TEST_ASSERT_TRUE(writeDummyEpdfont(plain));

  StreamingEpdFontFamily fam;
  const char *dirs[] = {"/tmp", nullptr};
  TEST_ASSERT_TRUE(fam.load("myfont", dirs));
  TEST_ASSERT_TRUE(fam.isLoaded());
  remove(path);
  remove(plain);
}

void test_streaming_epd_font_family_fallback_chain(void) {
  // Only regular loaded: BOLD/ITALIC/BOLD_ITALIC should resolve to REGULAR
  const char *path = "/tmp/fbtest-regular.epdfont";
  TEST_ASSERT_TRUE(writeDummyEpdfont(path));

  StreamingEpdFontFamily fam;
  const char *dirs[] = {"/tmp", nullptr};
  TEST_ASSERT_TRUE(fam.load("fbtest", dirs));

  // resolveSlot must always return the regular slot when no variants exist
  StreamingEpdFont *reg = fam.resolveSlot(EpdFontFamily::REGULAR);
  StreamingEpdFont *bold = fam.resolveSlot(EpdFontFamily::BOLD);
  StreamingEpdFont *italic = fam.resolveSlot(EpdFontFamily::ITALIC);
  StreamingEpdFont *boldItalic = fam.resolveSlot(EpdFontFamily::BOLD_ITALIC);

  TEST_ASSERT_NOT_NULL(reg);
  TEST_ASSERT_EQUAL_PTR(reg, bold);       // BOLD falls back to REGULAR
  TEST_ASSERT_EQUAL_PTR(reg, italic);     // ITALIC falls back to REGULAR
  TEST_ASSERT_EQUAL_PTR(reg, boldItalic); // BOLD_ITALIC falls back to REGULAR
  remove(path);
}

void test_streaming_epd_font_family_all_styles(void) {
  // All four variants present: each resolveSlot should return its own slot
  const char *rpath = "/tmp/full-regular.epdfont";
  const char *bpath = "/tmp/full-bold.epdfont";
  const char *ipath = "/tmp/full-italic.epdfont";
  const char *bipath = "/tmp/full-bolditalic.epdfont";
  TEST_ASSERT_TRUE(writeDummyEpdfont(rpath));
  TEST_ASSERT_TRUE(writeDummyEpdfont(bpath));
  TEST_ASSERT_TRUE(writeDummyEpdfont(ipath));
  TEST_ASSERT_TRUE(writeDummyEpdfont(bipath));

  StreamingEpdFontFamily fam;
  const char *dirs[] = {"/tmp", nullptr};
  TEST_ASSERT_TRUE(fam.load("full", dirs));
  TEST_ASSERT_TRUE(fam.hasStyle(EpdFontFamily::REGULAR));
  TEST_ASSERT_TRUE(fam.hasStyle(EpdFontFamily::BOLD));
  TEST_ASSERT_TRUE(fam.hasStyle(EpdFontFamily::ITALIC));
  TEST_ASSERT_TRUE(fam.hasStyle(EpdFontFamily::BOLD_ITALIC));

  StreamingEpdFont *reg = fam.slot(EpdFontFamily::REGULAR);
  StreamingEpdFont *bold = fam.slot(EpdFontFamily::BOLD);
  StreamingEpdFont *ital = fam.slot(EpdFontFamily::ITALIC);
  StreamingEpdFont *bi = fam.slot(EpdFontFamily::BOLD_ITALIC);
  TEST_ASSERT_NOT_NULL(reg);
  TEST_ASSERT_NOT_NULL(bold);
  TEST_ASSERT_NOT_NULL(ital);
  TEST_ASSERT_NOT_NULL(bi);
  // Each resolves to its own distinct instance
  TEST_ASSERT_EQUAL_PTR(reg, fam.resolveSlot(EpdFontFamily::REGULAR));
  TEST_ASSERT_EQUAL_PTR(bold, fam.resolveSlot(EpdFontFamily::BOLD));
  TEST_ASSERT_EQUAL_PTR(ital, fam.resolveSlot(EpdFontFamily::ITALIC));
  TEST_ASSERT_EQUAL_PTR(bi, fam.resolveSlot(EpdFontFamily::BOLD_ITALIC));
  remove(rpath);
  remove(bpath);
  remove(ipath);
  remove(bipath);
}

void test_streaming_epd_font_family_missing_regular_fails(void) {
  // No files at all — load() must fail
  StreamingEpdFontFamily fam;
  const char *dirs[] = {"/tmp/nonexistent_dir", nullptr};
  TEST_ASSERT_FALSE(fam.load("ghost", dirs));
  TEST_ASSERT_FALSE(fam.isLoaded());
}

void test_streaming_epd_font_family_bold_italic_fallback_order(void) {
  // BOLD_ITALIC missing, BOLD present: BOLD_ITALIC should resolve to BOLD
  const char *rpath = "/tmp/partial-regular.epdfont";
  const char *bpath = "/tmp/partial-bold.epdfont";
  TEST_ASSERT_TRUE(writeDummyEpdfont(rpath));
  TEST_ASSERT_TRUE(writeDummyEpdfont(bpath));

  StreamingEpdFontFamily fam;
  const char *dirs[] = {"/tmp", nullptr};
  TEST_ASSERT_TRUE(fam.load("partial", dirs));
  TEST_ASSERT_TRUE(fam.hasStyle(EpdFontFamily::BOLD));
  TEST_ASSERT_FALSE(fam.hasStyle(EpdFontFamily::BOLD_ITALIC));

  StreamingEpdFont *bold = fam.slot(EpdFontFamily::BOLD);
  StreamingEpdFont *bi = fam.resolveSlot(EpdFontFamily::BOLD_ITALIC);
  TEST_ASSERT_EQUAL_PTR(bold, bi); // BOLD_ITALIC → BOLD
  remove(rpath);
  remove(bpath);
}

void test_streaming_epd_font_clear_cache(void) {
  StreamingEpdFont font;
  TEST_ASSERT_TRUE(font.load("test/fonts/orbitron-regular.epdfont"));
  TEST_ASSERT_TRUE(font.isLoaded());
  const EpdGlyph* g1 = font.getGlyph('A');
  TEST_ASSERT_NOT_NULL(g1);
  const uint8_t* b1 = font.getGlyphBitmap(g1);
  TEST_ASSERT_NOT_NULL(b1);

  font.clearCache();

  const EpdGlyph* g2 = font.getGlyph('A');
  TEST_ASSERT_NOT_NULL(g2);
  const uint8_t* b2 = font.getGlyphBitmap(g2);
  TEST_ASSERT_NOT_NULL(b2);
}

void test_missing_bold_with_italic_present(void) {
  if (access("test/fonts/test_no_bold/myfont.epdfont", F_OK) != 0) {
    TEST_IGNORE_MESSAGE("test_no_bold font not found");
    return;
  }

  StreamingEpdFontFamily fam;
  const char *dirs[] = {"test/fonts/test_no_bold", nullptr};
  TEST_ASSERT_TRUE(fam.load("myfont", dirs));
  TEST_ASSERT_TRUE(fam.hasStyle(EpdFontFamily::REGULAR));
  TEST_ASSERT_FALSE(fam.hasStyle(EpdFontFamily::BOLD));
  TEST_ASSERT_TRUE(fam.hasStyle(EpdFontFamily::ITALIC));
  TEST_ASSERT_FALSE(fam.hasStyle(EpdFontFamily::BOLD_ITALIC));

  TestDisplay display(800, 480);
  display.clear();

  EpdFont r(fam.getData(EpdFontFamily::REGULAR));
  EpdFont b(fam.getData(EpdFontFamily::BOLD));
  EpdFont i(fam.getData(EpdFontFamily::ITALIC));
  EpdFont bi(fam.getData(EpdFontFamily::BOLD_ITALIC));
  EpdFontFamily sysFam(&r, &b, &i, &bi);

  display.renderer.insertFont(100, sysFam);
  display.renderer.removeStreamingFont(100);
  if (fam.hasStyle(EpdFontFamily::REGULAR))
    display.renderer.setStreamingFont(100, EpdFontFamily::REGULAR, fam.slot(EpdFontFamily::REGULAR));
  if (fam.hasStyle(EpdFontFamily::BOLD))
    display.renderer.setStreamingFont(100, EpdFontFamily::BOLD, fam.slot(EpdFontFamily::BOLD));
  if (fam.hasStyle(EpdFontFamily::ITALIC))
    display.renderer.setStreamingFont(100, EpdFontFamily::ITALIC, fam.slot(EpdFontFamily::ITALIC));
  if (fam.hasStyle(EpdFontFamily::BOLD_ITALIC))
    display.renderer.setStreamingFont(100, EpdFontFamily::BOLD_ITALIC, fam.slot(EpdFontFamily::BOLD_ITALIC));

  auto countBlackPixels = [&]() {
    int count = 0;
    const uint8_t *fb = display.eink.getFrameBuffer();
    int size = display.getWidth() * display.getHeight() / 8;
    for (int idx = 0; idx < size; ++idx) {
      count += __builtin_popcount(~fb[idx] & 0xFF);
    }
    return count;
  };

  // Test Regular
  display.clear();
  display.renderer.drawText(100, 20, 50, "TestText", true, EpdFontFamily::REGULAR);
  int regPixels = countBlackPixels();
  char m1[64]; snprintf(m1, sizeof(m1), "Regular pixels: %d", regPixels); TEST_MESSAGE(m1);
  TEST_ASSERT_GREATER_THAN(0, regPixels);

  // Test Bold
  display.clear();
  display.renderer.drawText(100, 20, 50, "TestText", true, EpdFontFamily::BOLD);
  int boldPixels = countBlackPixels();
  char m2[64]; snprintf(m2, sizeof(m2), "Bold pixels: %d", boldPixels); TEST_MESSAGE(m2);
  TEST_ASSERT_GREATER_THAN(0, boldPixels);

  // Test Italic
  display.clear();
  display.renderer.drawText(100, 20, 50, "TestText", true, EpdFontFamily::ITALIC);
  int italicPixels = countBlackPixels();
  char m3[64]; snprintf(m3, sizeof(m3), "Italic pixels: %d", italicPixels); TEST_MESSAGE(m3);
  TEST_ASSERT_GREATER_THAN(0, italicPixels);

  // Test Bold-Italic
  display.clear();
  display.renderer.drawText(100, 20, 50, "TestText", true, EpdFontFamily::BOLD_ITALIC);
  int biPixels = countBlackPixels();
  char m4[64]; snprintf(m4, sizeof(m4), "Bold-Italic pixels: %d", biPixels); TEST_MESSAGE(m4);
  TEST_ASSERT_GREATER_THAN(0, biPixels);

  // Test RichText parsing and drawing
  display.clear();
  std::vector<TextRun> runs = InkRichTextParser::parse("This is **bold** and *italic* and ***both***.");
  auto blocks = display.renderer.wrapRichText(100, runs, 700, 10);
  TEST_ASSERT_GREATER_THAN(0, blocks.size());
  for (const auto& b : blocks) {
    display.renderer.drawRichText(100, 20, 100, b);
  }
  int richPixels = countBlackPixels();
  char m5[64]; snprintf(m5, sizeof(m5), "RichText pixels: %d", richPixels); TEST_MESSAGE(m5);
  TEST_ASSERT_GREATER_THAN(0, richPixels);

  // Clean up
  system("cmd /c rmdir /s /q test\\fonts\\test_no_bold");
}

void test_display_manager_trim_history(void) {
  TestDisplay display(800, 480);
  InkDisplayManager dm(display);

  // 1. Add 20 old lines
  for (int i = 0; i < 20; ++i) {
    WrappedLine wl;
    wl.isOld = true;
    wl.block.addRun("Old line", EpdFontFamily::REGULAR);
    dm.addWrappedLine(wl);
  }
  TEST_ASSERT_EQUAL(20, dm.getHistorySize());

  // 2. Add 35 new lines (representing a 2-page turn)
  for (int i = 0; i < 35; ++i) {
    WrappedLine wl;
    wl.isOld = false;
    char buf[32];
    snprintf(buf, sizeof(buf), "New line %d", i);
    wl.block.addRun(buf, EpdFontFamily::REGULAR);
    dm.addWrappedLine(wl);
  }
  TEST_ASSERT_EQUAL(55, dm.getHistorySize());

  // 3. Trim to target 50, hard max 75
  dm.trimHistory(50, 75);
  // Total size was 55 > 50. Phase 1 pops 5 old lines.
  // Result size should be 50.
  TEST_ASSERT_EQUAL(50, dm.getHistorySize());
  // The first line should still be an old line (15 old lines remain)
  TEST_ASSERT_TRUE(dm.getHistory().front().isOld);
  // All 35 new lines must still be present (new line 0 through 34)
  TEST_ASSERT_EQUAL_STRING("New line 0", dm.getHistory()[15].block.runs[0].text.c_str());
  TEST_ASSERT_EQUAL_STRING("New line 34", dm.getHistory()[49].block.runs[0].text.c_str());

  // 4. Now test when new lines alone exceed targetLines:
  // Add another 30 new lines (total: 15 old + 65 new = 80 lines)
  for (int i = 35; i < 65; ++i) {
    WrappedLine wl;
    wl.isOld = false;
    char buf[32];
    snprintf(buf, sizeof(buf), "New line %d", i);
    wl.block.addRun(buf, EpdFontFamily::REGULAR);
    dm.addWrappedLine(wl);
  }
  TEST_ASSERT_EQUAL(80, dm.getHistorySize());

  // Trim to target 50, hard max 75
  dm.trimHistory(50, 75);
  // Phase 1 pops all 15 old lines. Old lines are gone.
  // Remaining new lines = 65. Target is 50, but front is NOT old!
  // Phase 2: 65 <= 75 (hard max), so all 65 new lines are preserved!
  TEST_ASSERT_EQUAL(65, dm.getHistorySize());
  TEST_ASSERT_FALSE(dm.getHistory().front().isOld);
  TEST_ASSERT_EQUAL_STRING("New line 0", dm.getHistory().front().block.runs[0].text.c_str());

  // 5. Test hard max failsafe:
  // Add 30 more new lines (total: 65 + 30 = 95 new lines)
  for (int i = 65; i < 95; ++i) {
    WrappedLine wl;
    wl.isOld = false;
    char buf[32];
    snprintf(buf, sizeof(buf), "New line %d", i);
    wl.block.addRun(buf, EpdFontFamily::REGULAR);
    dm.addWrappedLine(wl);
  }
  TEST_ASSERT_EQUAL(95, dm.getHistorySize());

  // Trim with target 50, hard max 75
  dm.trimHistory(50, 75);
  // Total size must be capped at hardMaxLines (75) to prevent OOM
  TEST_ASSERT_EQUAL(75, dm.getHistorySize());
  // The first 20 lines (0..19) were popped as failsafe; front is now line 20
  TEST_ASSERT_EQUAL_STRING("New line 20", dm.getHistory().front().block.runs[0].text.c_str());

  // 6. Test single-argument trim (hardMaxLines == 0 -> defaults to targetLines)
  dm.trimHistory(25);
  TEST_ASSERT_EQUAL(25, dm.getHistorySize());
}

void test_sd_font_catalogue_family_detection(void) {
  // Write a font family into the fonts/ directory so SdFontCatalogue::scan()
  // picks it up. Verify that only the family root appears (no -bold/-italic
  // sub-entries).
#ifdef _WIN32
  _mkdir("fonts");
#else
  mkdir("fonts", 0777);
#endif
  const char *rpath = "fonts/tstsans-regular.epdfont";
  const char *bpath = "fonts/tstsans-bold.epdfont";
  const char *ipath = "fonts/tstsans-italic.epdfont";
  TEST_ASSERT_TRUE(writeDummyEpdfont(rpath));
  TEST_ASSERT_TRUE(writeDummyEpdfont(bpath));
  TEST_ASSERT_TRUE(writeDummyEpdfont(ipath));

  SdFontCatalogue cat;
  cat.scan();

  size_t count = cat.getCount();
  TEST_ASSERT_GREATER_THAN(0, count);

  // Find the tstsans entry — should appear exactly once (as "Tstsans")
  int foundCount = 0;
  const FontEntry *entries = cat.getEntries();
  for (size_t i = 0; i < count; i++) {
    const char *name = entries[i].displayName;
    // The root family entry should exist; variant files should NOT
    if (strstr(name, "Tstsans") || strstr(name, "tstsans")) {
      foundCount++;
    }
    // No entry's displayName should contain "-bold" or "-italic"
    TEST_ASSERT_NULL(strstr(name, "-bold"));
    TEST_ASSERT_NULL(strstr(name, "-italic"));
  }
  // tstsans-regular.epdfont should produce exactly one entry ("Tstsans")
  TEST_ASSERT_EQUAL_INT(1, foundCount);

  // Cleanup
  remove(rpath);
  remove(bpath);
  remove(ipath);
}

#include "hal/sdl/SDLStorage.h"

void test_image_widget_screenshot(void) {
  ensure_test_story_media();

  TestDisplay display;
  MockInput input;
  SDLStorage storage;
  InkEngine engine(display, input, storage);

  BootManager::setStoryPath("test/story/story.bin");
  engine.loadStory("test/story/story.bin");
  engine.update();

  saveBMP("test/golden/test_image_widget.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());

  TEST_ASSERT_EQUAL(1, 1);
}
void test_choice_reveal_interaction(void) {
  TestDisplay display;
  MockInput input;
  SDLStorage storage;
  InkEngine engine(display, input, storage);

  AppSettings settings = AppSettings::defaults();
  engine.applySettings(settings);

  InkDisplayManager dm(display);
  dm.setChoicesRevealed(false);
  TEST_ASSERT_FALSE(dm.isChoicesRevealed());
  TEST_ASSERT_EQUAL(0, dm.getIndicatorHeight()); // 0 when no choices

  dm.setupStoryEndedChoices();
  TEST_ASSERT_TRUE(dm.getIndicatorHeight() > 0);

  dm.revealChoices();
  TEST_ASSERT_TRUE(dm.isChoicesRevealed());

  BootManager::setStoryPath("test/story/story.bin");
  engine.loadStory("test/story/story.bin");
  engine.update();

  TEST_ASSERT_EQUAL(InkEngine::State::STORY_ENDED, engine.getState());
}

void test_choice_activation_skips_blink_when_touch_disabled(void) {
  TestDisplay display;
  MockInput input;
  SDLStorage storage;
  InkEngine engine(display, input, storage);

  AppSettings settings = AppSettings::defaults();
  settings.touchChoicesEnabled = false;

  InkDisplayManager dm(display);
  dm.applySettings(settings);
  dm.setupStoryEndedChoices();

  InkStoryManager story(storage);
  dm.flashChoiceActivation(story, settings, 2);

  // Selected choice is updated, but blinking choice remains unset (-1)
  TEST_ASSERT_EQUAL(2, dm.getSelectedChoice());
  TEST_ASSERT_EQUAL(-1, dm.getBlinkingChoice());
}

void test_story_metadata_save_path(void) {
  char saveBufFolder[256];
  char saveBufRootFile[256];

  // Story in a folder under /stories/ -> should use folder name (e.g.
  // /.eenk_saves/my_story.sav)
  StoryMetadata::getSavePath("/stories/my_story/game.bin", saveBufFolder,
                             sizeof(saveBufFolder));
  TEST_ASSERT_EQUAL_STRING("/.eenk_saves/my_story.sav", saveBufFolder);

  // Story with main.bin name in folder -> should use folder name
  StoryMetadata::getSavePath("/stories/interceptor/main.bin", saveBufFolder,
                             sizeof(saveBufFolder));
  TEST_ASSERT_EQUAL_STRING("/.eenk_saves/interceptor.sav", saveBufFolder);

  // Relative path inside folder -> should use folder name
  StoryMetadata::getSavePath("stories/my_story/story.bin", saveBufFolder,
                             sizeof(saveBufFolder));
  TEST_ASSERT_EQUAL_STRING("/.eenk_saves/my_story.sav", saveBufFolder);

  // Windows backslash path inside folder -> should use folder name
  StoryMetadata::getSavePath("stories\\my_story\\story.bin", saveBufFolder,
                             sizeof(saveBufFolder));
  TEST_ASSERT_EQUAL_STRING("/.eenk_saves/my_story.sav", saveBufFolder);

  // Story directly at root of /stories/ -> fallback to bin filename (e.g.
  // /.eenk_saves/my_story.bin.sav)
  StoryMetadata::getSavePath("/stories/my_story.bin", saveBufRootFile,
                             sizeof(saveBufRootFile));
  TEST_ASSERT_EQUAL_STRING("/.eenk_saves/my_story.bin.sav", saveBufRootFile);

  // VERIFY NO COLLISION: folder /stories/my_story/ and root file
  // /stories/my_story.bin have distinct save paths!
  TEST_ASSERT_NOT_EQUAL(0, strcmp(saveBufFolder, saveBufRootFile));

  // Relative path directly at root of stories/ -> fallback to bin filename
  StoryMetadata::getSavePath("stories/the_intercept.bin", saveBufRootFile,
                             sizeof(saveBufRootFile));
  TEST_ASSERT_EQUAL_STRING("/.eenk_saves/the_intercept.bin.sav",
                           saveBufRootFile);

  // Bin file without directory -> fallback to bin filename
  StoryMetadata::getSavePath("the_intercept.bin", saveBufRootFile,
                             sizeof(saveBufRootFile));
  TEST_ASSERT_EQUAL_STRING("/.eenk_saves/the_intercept.bin.sav",
                           saveBufRootFile);
}

void test_rich_text_parser(void) {
  auto runs =
      InkRichTextParser::parse("Line 1<br>Line 2<br/>Line 3<br /><b>Bold</b> "
                               "<i>Italic</i> **MDBold** *MDItalic*");
  std::string fullText = "";
  for (const auto &r : runs) {
    fullText += r.text;
  }
  TEST_ASSERT_EQUAL_STRING(
      "Line 1\nLine 2\nLine 3\nBold Italic MDBold MDItalic", fullText.c_str());
  TEST_ASSERT_TRUE(runs.size() >= 5);
}

void test_builtin_literata_rendering(void) {
  EpdFont fontReg(&literata_medium_2b);
  EpdFont fontBold(&literata_medium_bold_2b);
  EpdFont fontItalic(&literata_medium_italic_2b);

  // Test space codepoint 32
  const EpdGlyph *gSpace = fontReg.getGlyph(32);
  TEST_ASSERT_NOT_NULL(gSpace);
  TEST_ASSERT_TRUE(gSpace->advanceX > 0);

  // Test basic letter
  const EpdGlyph *gA = fontReg.getGlyph('A');
  TEST_ASSERT_NOT_NULL(gA);
  TEST_ASSERT_TRUE(gA->width > 0);
  TEST_ASSERT_TRUE(gA->height > 0);

  // Test dimensions
  int w = 0, h = 0;
  fontReg.getTextDimensions("Hello Literata serif text", &w, &h);
  TEST_ASSERT_TRUE(w > 0);
  TEST_ASSERT_TRUE(h > 0);

  // Test family rendering with GfxRenderer
  TestDisplay display;
  display.clear();
  EpdFontFamily litFamily(&fontReg, &fontBold, &fontItalic);
  display.renderer.insertFont(70, litFamily);
  display.renderer.drawText(
      70, 20, 100,
      "Literata Serif: The quick brown fox jumps over the lazy dog");
  display.renderer.drawText(70, 20, 150, "Literata Italic text", true,
                            EpdFontFamily::ITALIC);
  display.renderer.drawText(70, 20, 200, "Literata Bold text", true,
                            EpdFontFamily::BOLD);
}

void test_save_manager_enk2_serialization(void) {
  SDLStorage storage;
  StorySaveManager mgr;
  const char *testSavePath = "test/test_save.sav";
  mgr.init(testSavePath, 0x12345678);

  uint8_t snapMain[] = {1, 2, 3, 4, 5};
  std::deque<WrappedLine> histMain;
  histMain.push_back({TextBlock("Line 1"), false, false, "", 0, true});
  mgr.saveMainProgress(snapMain, sizeof(snapMain), histMain);

  uint8_t snapCp1[] = {10, 20};
  std::deque<WrappedLine> histCp1;
  histCp1.push_back({TextBlock("Cp 1"), false, false, "", 0, true});
  mgr.saveCheckpoint("", snapCp1, sizeof(snapCp1), histCp1);

  uint8_t snapCh1[] = {30, 40};
  std::deque<WrappedLine> histCh1;
  histCh1.push_back({TextBlock("Ch 1"), false, false, "", 0, true});
  mgr.saveCheckpoint("The Plan", snapCh1, sizeof(snapCh1), histCh1);

  TEST_ASSERT_TRUE(mgr.writeSaveFile(storage));

  StorySaveManager mgr2;
  mgr2.init(testSavePath, 0x12345678);
  TEST_ASSERT_TRUE(mgr2.loadSaveFile(storage));
  TEST_ASSERT_TRUE(mgr2.hasMainProgress());
  TEST_ASSERT_EQUAL(5, mgr2.getMainSnapshot().size());
  TEST_ASSERT_EQUAL(1, mgr2.getMainHistory().size());

  TEST_ASSERT_TRUE(mgr2.hasUnnamedCheckpoint());
  TEST_ASSERT_TRUE(mgr2.hasNamedCheckpoints());
  TEST_ASSERT_EQUAL(2, mgr2.getCheckpoints().size());

  storage.deleteFile(testSavePath);
}

void test_save_manager_streaming_large_save(void) {
  SDLStorage storage;
  StorySaveManager mgr;
  const char *testSavePath = "test/test_large_streaming.sav";

  mgr.init(testSavePath, 0x1119cd91);
  uint8_t dummySnap[256] = {1, 2, 3};
  std::deque<WrappedLine> dummyHist;
  dummyHist.push_back({TextBlock("Prologue text"), false, false, "", 0, true});

  mgr.saveCheckpoint("Chapter 1", dummySnap, sizeof(dummySnap), dummyHist);
  mgr.saveCheckpoint("Chapter 2", dummySnap, sizeof(dummySnap), dummyHist);
  mgr.saveCheckpoint("Chapter 3", dummySnap, sizeof(dummySnap), dummyHist);
  mgr.saveCheckpoint("Chapter 4", dummySnap, sizeof(dummySnap), dummyHist);
  mgr.saveMainProgress(dummySnap, sizeof(dummySnap), dummyHist);
  TEST_ASSERT_TRUE(mgr.writeSaveFile(storage));

  StorySaveManager mgr2;
  mgr2.init(testSavePath, 0x1119cd91);
  TEST_ASSERT_TRUE(mgr2.loadSaveFile(storage));
  TEST_ASSERT_TRUE(mgr2.hasMainProgress());
  TEST_ASSERT_EQUAL(sizeof(dummySnap), mgr2.getMainSnapshot().size());
  TEST_ASSERT_EQUAL(4, mgr2.getCheckpoints().size());

  // Verify lazy-loaded in RAM: snapshotData vector MUST be empty to save heap!
  TEST_ASSERT_TRUE(mgr2.getCheckpoints()[0].snapshotData.empty());
  TEST_ASSERT_EQUAL_STRING("Chapter 1", mgr2.getCheckpoints()[0].title.c_str());
  TEST_ASSERT_EQUAL(sizeof(dummySnap), mgr2.getCheckpoints()[0].snapshotLen);

  TEST_ASSERT_TRUE(mgr2.getCheckpoints()[3].snapshotData.empty());
  TEST_ASSERT_EQUAL_STRING("Chapter 4", mgr2.getCheckpoints()[3].title.c_str());
  TEST_ASSERT_EQUAL(sizeof(dummySnap), mgr2.getCheckpoints()[3].snapshotLen);

  // Test rewriting save file with disk-streamed checkpoints
  TEST_ASSERT_TRUE(mgr2.writeSaveFile(storage));

  // Reload and verify integrity
  StorySaveManager mgr3;
  mgr3.init(testSavePath, 0x1119cd91);
  TEST_ASSERT_TRUE(mgr3.loadSaveFile(storage));
  TEST_ASSERT_TRUE(mgr3.hasMainProgress());
  TEST_ASSERT_EQUAL(sizeof(dummySnap), mgr3.getMainSnapshot().size());
  TEST_ASSERT_EQUAL(4, mgr3.getCheckpoints().size());
  TEST_ASSERT_EQUAL_STRING("Chapter 1", mgr3.getCheckpoints()[0].title.c_str());
  TEST_ASSERT_EQUAL_STRING("Chapter 4", mgr3.getCheckpoints()[3].title.c_str());

  storage.deleteFile(testSavePath);
}

void test_checkpoint_then_save_main(void) {
  SDLStorage storage;
  StorySaveManager mgr;
  const char *testSavePath = "test/test_cp_then_save.sav";
  mgr.init(testSavePath, 0x46b28ab5);

  // 1. Checkpoint triggered at start of story
  uint8_t snapCp[] = {10, 20, 30, 40, 50};
  std::deque<WrappedLine> histCp;
  mgr.saveCheckpoint("Prologue", snapCp, sizeof(snapCp), histCp);
  TEST_ASSERT_TRUE(mgr.writeSaveFile(storage));

  // Verify file has has_main = 0
  {
    StorySaveManager verifyMgr;
    verifyMgr.init(testSavePath, 0x46b28ab5);
    TEST_ASSERT_TRUE(verifyMgr.loadSaveFile(storage));
    TEST_ASSERT_FALSE(verifyMgr.hasMainProgress());
    TEST_ASSERT_EQUAL(1, verifyMgr.getCheckpoints().size());
  }

  // 2. User plays further, then saves main progress
  uint8_t snapMain[] = {1, 2, 3, 4, 5, 6, 7, 8};
  std::deque<WrappedLine> histMain;
  histMain.push_back({TextBlock("Page 2 text"), false, false, "", 0, true});
  mgr.saveMainProgress(snapMain, sizeof(snapMain), histMain);

  // 3. User saves (Exit to menu or sleep)
  TEST_ASSERT_TRUE(mgr.writeSaveFile(storage));

  // 4. Verify save file has both main progress AND checkpoint
  {
    StorySaveManager verifyMgr;
    verifyMgr.init(testSavePath, 0x46b28ab5);
    TEST_ASSERT_TRUE(verifyMgr.loadSaveFile(storage));
    TEST_ASSERT_TRUE(verifyMgr.hasMainProgress());
    TEST_ASSERT_EQUAL(8, verifyMgr.getMainSnapshot().size());
    TEST_ASSERT_EQUAL(1, verifyMgr.getMainHistory().size());
    TEST_ASSERT_EQUAL(1, verifyMgr.getCheckpoints().size());
    TEST_ASSERT_EQUAL_STRING("Prologue", verifyMgr.getCheckpoints()[0].title.c_str());
  }

  storage.deleteFile(testSavePath);
}

void test_save_manager_borrowed_snapshot(void) {
  SDLStorage storage;
  StorySaveManager mgr;
  const char *testSavePath = "test/test_borrowed_snapshot.sav";
  storage.deleteFile(testSavePath);
  mgr.init(testSavePath, 0x46b28ab5);

  // 1. Save checkpoint using borrowed snapshot (no allocation of cp.snapshotData)
  uint8_t snapCp[] = {101, 102, 103, 104, 105};
  mgr.saveCheckpoint("Borrowed Chapter", snapCp, sizeof(snapCp), {}, /*borrowSnapshot=*/true);

  // 2. Save main progress using borrowed snapshot (no allocation of _mainSnapshot)
  uint8_t snapMain[] = {201, 202, 203};
  std::deque<WrappedLine> histMain;
  histMain.push_back({TextBlock("Borrowed main line"), false, false, "", 0, true});
  mgr.saveMainProgress(snapMain, sizeof(snapMain), histMain, /*borrowSnapshot=*/true);

  // 3. Write to disk
  TEST_ASSERT_TRUE(mgr.writeSaveFile(storage));

  // 4. Verify contents by loading into another manager
  {
    StorySaveManager verifyMgr;
    verifyMgr.init(testSavePath, 0x46b28ab5);
    TEST_ASSERT_TRUE(verifyMgr.loadSaveFile(storage));
    TEST_ASSERT_TRUE(verifyMgr.hasMainProgress());
    TEST_ASSERT_EQUAL(3, verifyMgr.getMainSnapshot().size());
    TEST_ASSERT_EQUAL(201, verifyMgr.getMainSnapshot()[0]);
    TEST_ASSERT_EQUAL(203, verifyMgr.getMainSnapshot()[2]);
    TEST_ASSERT_EQUAL(1, verifyMgr.getMainHistory().size());

    TEST_ASSERT_EQUAL(1, verifyMgr.getCheckpoints().size());
    TEST_ASSERT_EQUAL_STRING("Borrowed Chapter", verifyMgr.getCheckpoints()[0].title.c_str());
    TEST_ASSERT_EQUAL(5, verifyMgr.getCheckpoints()[0].snapshotLen);
  }

  storage.deleteFile(testSavePath);
}

void test_save_manager_concurrent_open_files(void) {
  SDLStorage storage;
  StorySaveManager mgr;
  const char *testSavePath = "test/test_concurrent_save.sav";
  mgr.init(testSavePath, 0x12345678);

  // Simulate multiple files open (like 4 font files + 1 media file)
  const int NUM_DUMMY_FILES = 6;
  FILE *dummyFps[NUM_DUMMY_FILES];
  for (int i = 0; i < NUM_DUMMY_FILES; ++i) {
    char dummyPath[64];
    snprintf(dummyPath, sizeof(dummyPath), "test/dummy_handle_%d.tmp", i);
    dummyFps[i] = fopen(dummyPath, "w+b");
    TEST_ASSERT_NOT_NULL(dummyFps[i]);
  }

  // 1. Initial checkpoint
  uint8_t snapCp1[] = {10, 20, 30};
  std::deque<WrappedLine> histCp1;
  mgr.saveCheckpoint("Chapter 1", snapCp1, sizeof(snapCp1), histCp1);
  TEST_ASSERT_TRUE(mgr.writeSaveFile(storage));

  // 2. Main progress and subsequent disk-streaming rewrite while files are open
  uint8_t snapMain[] = {1, 2, 3, 4, 5};
  std::deque<WrappedLine> histMain;
  histMain.push_back({TextBlock("Concurrent line"), false, false, "", 0, true});
  mgr.saveMainProgress(snapMain, sizeof(snapMain), histMain);

  // This triggers reading the old save and writing .tmp simultaneously
  TEST_ASSERT_TRUE(mgr.writeSaveFile(storage));

  // 3. Verify saved data
  {
    StorySaveManager verifyMgr;
    verifyMgr.init(testSavePath, 0x12345678);
    TEST_ASSERT_TRUE(verifyMgr.loadSaveFile(storage));
    TEST_ASSERT_TRUE(verifyMgr.hasMainProgress());
    TEST_ASSERT_EQUAL(5, verifyMgr.getMainSnapshot().size());
    TEST_ASSERT_EQUAL(1, verifyMgr.getCheckpoints().size());
    TEST_ASSERT_EQUAL_STRING("Chapter 1", verifyMgr.getCheckpoints()[0].title.c_str());
  }

  // Clean up dummy files
  for (int i = 0; i < NUM_DUMMY_FILES; ++i) {
    fclose(dummyFps[i]);
    char dummyPath[64];
    snprintf(dummyPath, sizeof(dummyPath), "test/dummy_handle_%d.tmp", i);
    remove(dummyPath);
  }
  storage.deleteFile(testSavePath);
}


void test_streaming_snapshot(void) {
  SDLStorage storage;
  InkStoryManager storyMgr(storage);
  StoryMetadata meta;
  std::string base, dir;
  bool loaded = storyMgr.loadStory("test/story/story.bin", meta, base, dir);
  TEST_ASSERT_TRUE(loaded);

  // Advance runner
  while (storyMgr.runner()->can_continue()) {
    storyMgr.runner()->getline_alloc();
  }

  // 1. Compare computeSnapshotSize with createSnapshot length
  size_t computedLen = storyMgr.computeSnapshotSize();
  TEST_ASSERT_GREATER_THAN(0, computedLen);

  size_t createdLen = 0;
  const unsigned char *createdSnap = storyMgr.createSnapshot(&createdLen);
  TEST_ASSERT_NOT_NULL(createdSnap);
  TEST_ASSERT_EQUAL(createdLen, computedLen);

  // 2. Stream into memory writer
  class MemoryFileWriter : public IFileWriter {
  public:
    std::vector<uint8_t> buffer;
    bool write(const void *data, size_t size) override {
      const uint8_t *p = static_cast<const uint8_t *>(data);
      buffer.insert(buffer.end(), p, p + size);
      return true;
    }
  };

  MemoryFileWriter memWriter;
  size_t streamedLen = storyMgr.streamSnapshotTo(memWriter);
  TEST_ASSERT_EQUAL(computedLen, streamedLen);
  TEST_ASSERT_EQUAL(computedLen, memWriter.buffer.size());

  // 3. Byte-by-byte comparison between streamed snapshot and created snapshot
  TEST_ASSERT_EQUAL_INT(0, memcmp(createdSnap, memWriter.buffer.data(), computedLen));

  // 4. Test loading streamed snapshot into a fresh runner
  InkStoryManager restoreMgr(storage);
  TEST_ASSERT_TRUE(restoreMgr.loadStory("test/story/story.bin", meta, base, dir));
  TEST_ASSERT_TRUE(restoreMgr.loadSnapshot(memWriter.buffer.data(), memWriter.buffer.size()));

  // 5. Test end-to-end streaming save to disk and restore
  const char *testSavePath = "test/test_streaming_save.sav";
  storage.deleteFile(testSavePath);

  StorySaveManager saveMgr;
  saveMgr.init(testSavePath, 0x12345678);
  std::deque<WrappedLine> dummyHist;
  saveMgr.saveCheckpointStreaming("Chapter 1", computedLen, dummyHist,
    [&storyMgr](IFileWriter &w) -> size_t {
      return storyMgr.streamSnapshotTo(w);
    });
  TEST_ASSERT_TRUE(saveMgr.writeSaveFile(storage));

  // Verify file was written
  TEST_ASSERT_TRUE(storage.fileExists(testSavePath));

  // Verify restore from file
  InkStoryManager fileRestoreStory(storage);
  TEST_ASSERT_TRUE(fileRestoreStory.loadStory("test/story/story.bin", meta, base, dir));
  TestDisplay testDisp;
  InkDisplayManager fileRestoreDisp(testDisp);
  TEST_ASSERT_TRUE(saveMgr.restoreCheckpoint(0, fileRestoreStory, fileRestoreDisp, &storage));

  storage.deleteFile(testSavePath);
}

void test_psyphon_snapshot_and_corrupt_save_recovery(void) {
  SDLStorage storage;
  StoryMetadata meta;
  std::string base, dir;
  InkStoryManager storyMgr(storage);

  const char *psyphonPath = "docs/assets-webonly/stories/psyphon/core.bin";
  TEST_ASSERT_TRUE(storyMgr.loadStory(psyphonPath, meta, base, dir));

  // Advance to choices
  while (storyMgr.runner()->can_continue()) {
    storyMgr.runner()->getline_alloc();
  }
  TEST_ASSERT_TRUE(storyMgr.runner()->has_choices());
  size_t nChoices = storyMgr.runner()->num_choices();
  TEST_ASSERT_GREATER_THAN(0, nChoices);

  // 1. Create snapshot with active choices and restore it
  size_t snapLen = 0;
  const unsigned char *snapData = storyMgr.createSnapshot(&snapLen);
  TEST_ASSERT_NOT_NULL(snapData);
  TEST_ASSERT_GREATER_THAN(0, snapLen);

  InkStoryManager restoreMgr(storage);
  TEST_ASSERT_TRUE(restoreMgr.loadStory(psyphonPath, meta, base, dir));
  TEST_ASSERT_TRUE(restoreMgr.loadSnapshot(snapData, snapLen));
  TEST_ASSERT_NOT_NULL(restoreMgr.runner().get());
  TEST_ASSERT_EQUAL(nChoices, restoreMgr.runner()->num_choices());

  // 2. Test corrupted / incompatible snapshot handling: runner must not be left null
  uint8_t garbageSnap[64] = {0xFF, 0xEE, 0xDD, 0xCC};
  TEST_ASSERT_FALSE(restoreMgr.loadSnapshot(garbageSnap, sizeof(garbageSnap)));
  TEST_ASSERT_NOT_NULL(restoreMgr.runner().get());

  // 3. Test InkEngine loadStory with corrupt / incompatible save file
  char testSavePath[256] = {};
  StoryMetadata::getSavePath(psyphonPath, testSavePath, sizeof(testSavePath));
  storage.deleteFile(testSavePath);
  storage.writeFileBinary(testSavePath, garbageSnap, sizeof(garbageSnap));

  TestDisplay testDisp;
  MockInput testInput;
  InkEngine engine(testDisp, testInput, storage);
  TEST_ASSERT_TRUE(engine.loadStory(psyphonPath));

  // Runner must be valid and engine should update without hanging
  TEST_ASSERT_NOT_NULL(engine.getStoryManager().runner().get());
  engine.update();
  storage.deleteFile(testSavePath);
}

void test_save_manager_universal_key_deduplication(void) {
  StorySaveManager mgr;
  mgr.init("test/dummy.sav", 0x11223344);

  uint8_t dummySnap[] = {1, 2, 3};
  std::deque<WrappedLine> dummyHist;

  // Save unnamed 1
  mgr.saveCheckpoint("", dummySnap, sizeof(dummySnap), dummyHist);
  TEST_ASSERT_EQUAL(1, mgr.getCheckpoints().size());
  TEST_ASSERT_EQUAL(0, mgr.getUnnamedCheckpointIndex());

  // Save named "Chapter 1"
  mgr.saveCheckpoint("Chapter 1", dummySnap, sizeof(dummySnap), dummyHist);
  TEST_ASSERT_EQUAL(2, mgr.getCheckpoints().size());
  TEST_ASSERT_EQUAL(0, mgr.getUnnamedCheckpointIndex());

  // Save unnamed 2 -> should prune older unnamed and append at tail (index 1)
  mgr.saveCheckpoint("", dummySnap, sizeof(dummySnap), dummyHist);
  TEST_ASSERT_EQUAL(2, mgr.getCheckpoints().size());
  TEST_ASSERT_EQUAL_STRING("Chapter 1", mgr.getCheckpoints()[0].title.c_str());
  TEST_ASSERT_EQUAL_STRING("", mgr.getCheckpoints()[1].title.c_str());
  TEST_ASSERT_EQUAL(1, mgr.getUnnamedCheckpointIndex());

  // Save named "Chapter 1" again -> should prune index 0 and append at tail
  // (index 1)
  mgr.saveCheckpoint("Chapter 1", dummySnap, sizeof(dummySnap), dummyHist);
  TEST_ASSERT_EQUAL(2, mgr.getCheckpoints().size());
  TEST_ASSERT_EQUAL_STRING("", mgr.getCheckpoints()[0].title.c_str());
  TEST_ASSERT_EQUAL_STRING("Chapter 1", mgr.getCheckpoints()[1].title.c_str());
}

void test_save_manager_restart_clear(void) {
  SDLStorage storage;
  StorySaveManager mgr;
  const char *testSavePath = "test/test_clear.sav";
  mgr.init(testSavePath, 0x12345678);

  uint8_t snap[] = {1};
  std::deque<WrappedLine> hist;
  mgr.saveMainProgress(snap, sizeof(snap), hist);
  mgr.saveCheckpoint("Ch1", snap, sizeof(snap), hist);
  mgr.writeSaveFile(storage);

  TEST_ASSERT_TRUE(storage.fileExists(testSavePath));
  mgr.clearAll(storage);

  TEST_ASSERT_FALSE(mgr.hasMainProgress());
  TEST_ASSERT_EQUAL(0, mgr.getCheckpoints().size());
  TEST_ASSERT_FALSE(storage.fileExists(testSavePath));
}

void test_save_manager_tmp_recovery(void) {
  SDLStorage storage;
  const char *savePath = "test/scratch_tmp_recovery.sav";
  const char *tmpPath = "test/scratch_tmp_recovery.sav.tmp";
  storage.deleteFile(savePath);
  storage.deleteFile(tmpPath);

  StorySaveManager writer;
  writer.init(savePath, 0xCAFEBABE);
  uint8_t snap[] = {10, 20, 30, 40};
  std::deque<WrappedLine> hist;
  writer.saveCheckpoint("Chapter 1", snap, sizeof(snap), hist);
  TEST_ASSERT_TRUE(writer.writeSaveFile(storage));
  TEST_ASSERT_TRUE(storage.fileExists(savePath));

  // 1. Simulate power loss between deleteFile(.sav) and renameFile(.sav.tmp, .sav)
  TEST_ASSERT_TRUE(storage.renameFile(savePath, tmpPath));
  TEST_ASSERT_FALSE(storage.fileExists(savePath));
  TEST_ASSERT_TRUE(storage.fileExists(tmpPath));

  StorySaveManager recovered;
  recovered.init(savePath, 0xCAFEBABE);
  TEST_ASSERT_TRUE(recovered.loadSaveFile(storage, nullptr));
  TEST_ASSERT_TRUE(storage.fileExists(savePath));
  TEST_ASSERT_FALSE(storage.fileExists(tmpPath));
  TEST_ASSERT_EQUAL(1, (int)recovered.getCheckpoints().size());
  TEST_ASSERT_EQUAL_STRING("Chapter 1",
                           recovered.getCheckpoints()[0].title.c_str());

  // 2. Simulate orphaned .sav.tmp left alongside a valid .sav (interrupted write)
  const uint8_t garbage[] = {'B', 'A', 'D'};
  TEST_ASSERT_TRUE(storage.writeFileBinary(tmpPath, garbage, sizeof(garbage)));
  TEST_ASSERT_TRUE(storage.fileExists(tmpPath));

  StorySaveManager clean;
  clean.init(savePath, 0xCAFEBABE);
  TEST_ASSERT_TRUE(clean.loadSaveFile(storage, nullptr));
  TEST_ASSERT_FALSE(storage.fileExists(tmpPath));
  TEST_ASSERT_EQUAL(1, (int)clean.getCheckpoints().size());

  // 3. clearAll removes both .sav and any leftover .sav.tmp
  TEST_ASSERT_TRUE(storage.writeFileBinary(tmpPath, garbage, sizeof(garbage)));
  clean.clearAll(storage);
  TEST_ASSERT_FALSE(storage.fileExists(savePath));
  TEST_ASSERT_FALSE(storage.fileExists(tmpPath));
}

void test_auto_checkpoint_disabled_by_default(void) {
  SDLStorage storage;
  TestDisplay display;
  MockInput input;
  InkEngine engine(display, input, storage);

  const char *storyPath = "docs/assets-webonly/stories/the_intercept/story.bin";
  const char *savePath = "test/scratch_autocp_off.sav";
  storage.deleteFile(savePath);

  TEST_ASSERT_TRUE(engine.loadStory(storyPath));
  TEST_ASSERT_FALSE(engine.isAutoCheckpointEnabled());

  engine.getSaveManager().init(savePath, engine.getSaveManager().getStoryHash());
  engine.update(); // RUNNING_TEXT -> WAITING_INPUT
  TEST_ASSERT_EQUAL(InkEngine::State::WAITING_INPUT, engine.getState());
  TEST_ASSERT_TRUE(engine.getStoryManager().runner()->has_choices());

  TEST_ASSERT_TRUE(engine.choose(0));
  TEST_ASSERT_FALSE(engine.getSaveManager().hasUnnamedCheckpoint());
  TEST_ASSERT_FALSE(storage.fileExists(savePath));
}

void test_auto_checkpoint_pre_choice_and_rewind(void) {
  SDLStorage storage;
  const char *srcStory = "docs/assets-webonly/stories/the_intercept/story.bin";
  const char *patchedStory = "test/scratch_autocp_story.bin";
  const char *savePath = "test/scratch_autocp_on.sav";
  storage.deleteFile(patchedStory);
  storage.deleteFile(savePath);
  storage.deleteFile("test/scratch_autocp_on.sav.tmp");

  // Clone the_intercept/story.bin and set StoryMetadata::FLAG_AUTO_CHECKPOINT
  size_t rawSize = 0;
  const unsigned char *rawData = storage.readFileBinary(srcStory, &rawSize);
  TEST_ASSERT_NOT_NULL(rawData);
  TEST_ASSERT_TRUE(rawSize > StoryMetadata::SIZE);

  std::vector<uint8_t> patched(rawData, rawData + rawSize);
  storage.freeBuffer(rawData);

  StoryMetadata meta;
  TEST_ASSERT_TRUE(StoryMetadata::parse(patched.data(), patched.size(), &meta));
  TEST_ASSERT_FALSE(meta.hasAutoCheckpoint());
  meta.flags |= StoryMetadata::FLAG_AUTO_CHECKPOINT;
  memcpy(patched.data(), &meta, StoryMetadata::SIZE);
  TEST_ASSERT_TRUE(
      storage.writeFileBinary(patchedStory, patched.data(), patched.size()));

  TestDisplay display;
  MockInput input;
  InkEngine engine(display, input, storage);
  TEST_ASSERT_TRUE(engine.loadStory(patchedStory));
  TEST_ASSERT_TRUE(engine.isAutoCheckpointEnabled());

  uint32_t hash = engine.getSaveManager().getStoryHash();
  engine.getSaveManager().init(savePath, hash);

  // Advance to first choice prompt
  engine.update();
  TEST_ASSERT_EQUAL(InkEngine::State::WAITING_INPUT, engine.getState());
  auto &runner = engine.getStoryManager().runner();
  TEST_ASSERT_TRUE(runner->has_choices());
  size_t beforeChoiceCount = runner->num_choices();
  std::string beforeChoice0 = runner->get_choice(0)->text();
  size_t beforeHistSize = engine.getDisplayManager().getHistorySize();
  TEST_ASSERT_GREATER_THAN(0, beforeHistSize);
  TEST_ASSERT_FALSE(engine.getDisplayManager().getHistory().back().isOld);

  // Confirm choice 0 -> auto-checkpoint must capture pre-choice state
  TEST_ASSERT_TRUE(engine.choose(0));
  TEST_ASSERT_TRUE(engine.getSaveManager().hasUnnamedCheckpoint());
  TEST_ASSERT_TRUE(storage.fileExists(savePath));

  // Advance text after the choice
  engine.update();
  TEST_ASSERT_GREATER_THAN(beforeHistSize,
                           engine.getDisplayManager().getHistorySize());

  // Add a named checkpoint after the choice ("abandoned future")
  engine.triggerCheckpoint("Chapter After Choice");
  TEST_ASSERT_EQUAL(2, (int)engine.getSaveManager().getCheckpoints().size());
  TEST_ASSERT_TRUE(engine.getSaveManager().hasNamedCheckpoints());

  // Rewind to the auto-saved unnamed checkpoint
  int cpIdx = engine.getSaveManager().getUnnamedCheckpointIndex();
  TEST_ASSERT_EQUAL(0, cpIdx);
  TEST_ASSERT_TRUE(engine.getSaveManager().restoreCheckpoint(
      static_cast<size_t>(cpIdx), engine.getStoryManager(),
      engine.getDisplayManager(), &storage));
  TEST_ASSERT_TRUE(engine.getSaveManager().writeSaveFile(storage));
  engine.setState(InkEngine::State::RUNNING_TEXT);
  engine.update();

  // Verify exact pre-choice state restored: choices, undimmed history, pruned future
  TEST_ASSERT_EQUAL(InkEngine::State::WAITING_INPUT, engine.getState());
  TEST_ASSERT_TRUE(engine.getStoryManager().runner()->has_choices());
  TEST_ASSERT_EQUAL(beforeChoiceCount,
                    engine.getStoryManager().runner()->num_choices());
  TEST_ASSERT_EQUAL_STRING(
      beforeChoice0.c_str(),
      engine.getStoryManager().runner()->get_choice(0)->text());
  TEST_ASSERT_EQUAL(beforeHistSize, engine.getDisplayManager().getHistorySize());
  TEST_ASSERT_FALSE(engine.getDisplayManager().getHistory().back().isOld);
  TEST_ASSERT_FALSE(engine.getSaveManager().hasNamedCheckpoints());
  TEST_ASSERT_EQUAL(1, (int)engine.getSaveManager().getCheckpoints().size());

  // Verify persistence across reload
  StorySaveManager reloaded;
  reloaded.init(savePath, hash);
  TEST_ASSERT_TRUE(reloaded.loadSaveFile(storage, &engine.getStoryManager()));
  TEST_ASSERT_TRUE(reloaded.hasUnnamedCheckpoint());

  storage.deleteFile(patchedStory);
  storage.deleteFile(savePath);
  storage.deleteFile("test/scratch_autocp_on.sav.tmp");
}

void test_checkpoint_borrowed_disk_backed(void) {
  TestDisplay display;
  MockInput input;
  SDLStorage storage;
  InkEngine engine(display, input, storage);

  BootManager::setStoryPath("test/story/story.bin");
  TEST_ASSERT_TRUE(engine.loadStory("test/story/story.bin"));
  engine.update();

  const char *savePath = "test/story/scratch_borrowed.sav";
  storage.deleteFile(savePath);
  storage.deleteFile("test/story/scratch_borrowed.sav.tmp");

  StorySaveManager &mgr = engine.getSaveManager();
  mgr.init(savePath, mgr.getStoryHash());

  std::vector<std::string> beforeTexts;
  for (const auto &l : engine.getDisplayManager().getHistory()) {
    beforeTexts.push_back(l.block.getText());
  }
  TEST_ASSERT_TRUE(beforeTexts.size() > 0);

  size_t snapLen = engine.getSnapshotSize();
  TEST_ASSERT_TRUE(snapLen > 0);
  mgr.saveCheckpointBorrowed(
      "", snapLen, engine.getDisplayManager().getHistory(),
      [&](IFileWriter &w) -> size_t {
        return engine.getStoryManager().streamSnapshotTo(w);
      });
  TEST_ASSERT_TRUE(mgr.writeSaveFile(storage));

  // After persist, checkpoint is disk-backed (no RAM history, no dangling borrow).
  TEST_ASSERT_EQUAL(1, (int)mgr.getCheckpoints().size());
  TEST_ASSERT_TRUE(mgr.getCheckpoints()[0].history.empty());
  TEST_ASSERT_NULL(mgr.getCheckpoints()[0].borrowedHistory);
  TEST_ASSERT_TRUE(mgr.getCheckpoints()[0].fileOffset > 0);

  // Load into a fresh manager: histories stay on disk without allocating a deque.
  StorySaveManager mgr2;
  mgr2.init(savePath, mgr.getStoryHash());
  TEST_ASSERT_TRUE(mgr2.loadSaveFile(storage, nullptr));
  TEST_ASSERT_EQUAL(1, (int)mgr2.getCheckpoints().size());
  TEST_ASSERT_TRUE(mgr2.getCheckpoints()[0].history.empty());

  // Restore loads history directly from SD on demand.
  InkStoryManager story2(storage);
  StoryMetadata meta;
  std::string base, dir;
  TEST_ASSERT_TRUE(story2.loadStory("test/story/story.bin", meta, base, dir));
  TestDisplay disp2;
  InkDisplayManager idm2(disp2);
  TEST_ASSERT_TRUE(mgr2.restoreCheckpoint(0, story2, idm2, &storage));
  const auto &after = idm2.getHistory();
  TEST_ASSERT_EQUAL(beforeTexts.size(), after.size());
  for (size_t i = 0; i < beforeTexts.size(); ++i) {
    TEST_ASSERT_EQUAL_STRING(beforeTexts[i].c_str(),
                             after[i].block.getText().c_str());
  }

  storage.deleteFile(savePath);
  storage.deleteFile("test/story/scratch_borrowed.sav.tmp");
}

void test_truncation_preserves_disk_history(void) {
  TestDisplay display;
  MockInput input;
  SDLStorage storage;
  InkEngine engine(display, input, storage);

  BootManager::setStoryPath("test/story/story.bin");
  TEST_ASSERT_TRUE(engine.loadStory("test/story/story.bin"));
  engine.update();

  const char *savePath = "test/story/scratch_trunc.sav";
  storage.deleteFile(savePath);
  storage.deleteFile("test/story/scratch_trunc.sav.tmp");

  StorySaveManager &mgr = engine.getSaveManager();
  mgr.init(savePath, mgr.getStoryHash());
  const auto &hist = engine.getDisplayManager().getHistory();
  TEST_ASSERT_TRUE(hist.size() > 0);

  size_t len = 0;
  const unsigned char *snap = engine.createSnapshot(&len);
  TEST_ASSERT_NOT_NULL(snap);
  // Unnamed (with history) + named milestone (no history).
  mgr.saveCheckpoint("", snap, len, hist);
  mgr.saveCheckpoint("Chapter 1", snap, len, hist);
  engine.freeSnapshot();
  TEST_ASSERT_TRUE(mgr.writeSaveFile(storage));

  // Load fresh (disk-backed), rewind to unnamed (prunes Chapter 1),
  // persist truncation — history must survive via stream-copy without RAM deque.
  StorySaveManager mgr2;
  mgr2.init(savePath, mgr.getStoryHash());
  TEST_ASSERT_TRUE(mgr2.loadSaveFile(storage, nullptr));
  TEST_ASSERT_EQUAL(2, (int)mgr2.getCheckpoints().size());
  TEST_ASSERT_TRUE(mgr2.getCheckpoints()[0].history.empty());

  InkStoryManager story2(storage);
  StoryMetadata meta;
  std::string base, dir;
  TEST_ASSERT_TRUE(story2.loadStory("test/story/story.bin", meta, base, dir));
  TestDisplay disp2;
  InkDisplayManager idm2(disp2);
  TEST_ASSERT_TRUE(mgr2.restoreCheckpoint(0, story2, idm2, &storage));
  TEST_ASSERT_EQUAL(1, (int)mgr2.getCheckpoints().size());
  TEST_ASSERT_TRUE(mgr2.writeSaveFile(storage));

  // Reload and verify the unnamed checkpoint history survived truncation intact.
  StorySaveManager mgr3;
  mgr3.init(savePath, mgr.getStoryHash());
  TEST_ASSERT_TRUE(mgr3.loadSaveFile(storage, nullptr));
  TEST_ASSERT_EQUAL(1, (int)mgr3.getCheckpoints().size());
  InkStoryManager story3(storage);
  TEST_ASSERT_TRUE(story3.loadStory("test/story/story.bin", meta, base, dir));
  TestDisplay disp3;
  InkDisplayManager idm3(disp3);
  TEST_ASSERT_TRUE(mgr3.restoreCheckpoint(0, story3, idm3, &storage));
  TEST_ASSERT_EQUAL(hist.size(), idm3.getHistory().size());

  storage.deleteFile(savePath);
  storage.deleteFile("test/story/scratch_trunc.sav.tmp");
}

void test_save_manager_corrupt_size_caps_and_failed_write_prune(void) {
  SDLStorage storage;
  const char *corruptMain = "test/story/scratch_corrupt_main.sav";
  const char *corruptTitle = "test/story/scratch_corrupt_title.sav";
  storage.deleteFile(corruptMain);
  storage.deleteFile(corruptTitle);

  // 1. Corrupt ENK2 file claiming a 128 MiB main snapshot -> rejected cleanly
  TEST_ASSERT_TRUE(storage.writeStream(corruptMain, [](IFileWriter &w) {
    uint8_t data[13] = {
        'E', 'N', 'K', '2',
        0x11, 0x22, 0x33, 0x44, // hash
        1,                      // hasMain = true
        0x00, 0x00, 0x00, 0x08  // snapSize = 128 MiB (> 8 MiB cap)
    };
    return w.write(data, sizeof(data));
  }));
  StorySaveManager mgr1;
  mgr1.init(corruptMain, 0x44332211);
  TEST_ASSERT_FALSE(mgr1.loadSaveFile(storage, nullptr));

  // 2. Corrupt ENK2 file claiming a 1000-byte checkpoint title (> 512 cap) -> stopped safely
  TEST_ASSERT_TRUE(storage.writeStream(corruptTitle, [](IFileWriter &w) {
    uint8_t data[13] = {
        'E', 'N', 'K', '2',
        0x11, 0x22, 0x33, 0x44, // hash
        0,                      // hasMain = false
        1, 0,                   // cpCount = 1
        0xE8, 0x03              // titleLen = 1000 (> 512 cap)
    };
    return w.write(data, sizeof(data));
  }));
  StorySaveManager mgr2;
  mgr2.init(corruptTitle, 0x44332211);
  TEST_ASSERT_TRUE(mgr2.loadSaveFile(storage, nullptr));
  TEST_ASSERT_EQUAL(0, (int)mgr2.getCheckpoints().size());

  // 3. Failed streaming checkpoint write prunes unpersisted broken entry
  const char *prunePath = "test/story/scratch_prune_fail.sav";
  storage.deleteFile(prunePath);
  storage.deleteFile("test/story/scratch_prune_fail.sav.tmp");
  StorySaveManager mgr3;
  mgr3.init(prunePath, 0x44332211);
  std::deque<WrappedLine> emptyHist;
  mgr3.saveCheckpointBorrowed("", 64, emptyHist, [](IFileWriter &) -> size_t {
    return 0; // simulate stream failure
  });
  TEST_ASSERT_FALSE(mgr3.writeSaveFile(storage));
  TEST_ASSERT_EQUAL(0, (int)mgr3.getCheckpoints().size());

  storage.deleteFile(corruptMain);
  storage.deleteFile(corruptTitle);
  storage.deleteFile(prunePath);
  storage.deleteFile("test/story/scratch_prune_fail.sav.tmp");
}

void test_sdl_storage_virtual_save_path(void) {
  SDLStorage storage;
  const char *virtualPath = "/.eenk_saves/test_sdl_virtual.sav";
  const char *virtualTmp = "/.eenk_saves/test_sdl_virtual.sav.tmp";
  storage.deleteFile(virtualPath);
  storage.deleteFile(virtualTmp);

  const uint8_t payload[] = {'E', 'N', 'K', '2', 1, 2, 3, 4};
  TEST_ASSERT_TRUE(storage.writeStream(virtualTmp, [&](IFileWriter &w) {
    return w.write(payload, sizeof(payload));
  }));
  TEST_ASSERT_TRUE(storage.fileExists(virtualTmp));
  TEST_ASSERT_TRUE(storage.renameFile(virtualTmp, virtualPath));
  TEST_ASSERT_FALSE(storage.fileExists(virtualTmp));
  TEST_ASSERT_TRUE(storage.fileExists(virtualPath));

  uint8_t readBack[sizeof(payload)] = {};
  TEST_ASSERT_TRUE(storage.readStream(virtualPath, [&](IFileReader &r) {
    return r.read(readBack, sizeof(readBack)) == sizeof(readBack);
  }));
  TEST_ASSERT_EQUAL_UINT8_ARRAY(payload, readBack, sizeof(payload));

  TEST_ASSERT_TRUE(storage.deleteFile(virtualPath));
  TEST_ASSERT_FALSE(storage.fileExists(virtualPath));
}

void test_story_random_reseeding(void) {
  SDLStorage storage;
  StoryMetadata meta;
  std::string base, dir;

  if (storage.fileExists("stories/time-heist/test.bin")) {
    InkStoryManager storyMgr(storage);
    TEST_ASSERT_TRUE(storyMgr.loadStory("stories/time-heist/test.bin", meta, base, dir));
    TEST_ASSERT_TRUE(storyMgr.runner()->can_continue());

    std::string out1;
    while (storyMgr.runner()->can_continue()) {
      out1 += storyMgr.runner()->getline_alloc();
      out1 += "\n";
    }

    TEST_ASSERT_TRUE(storyMgr.createFreshRunner());
    TEST_ASSERT_TRUE(storyMgr.runner()->can_continue());

    std::string out2;
    while (storyMgr.runner()->can_continue()) {
      out2 += storyMgr.runner()->getline_alloc();
      out2 += "\n";
    }

    TEST_ASSERT_GREATER_THAN(0, out1.length());
    TEST_ASSERT_GREATER_THAN(0, out2.length());
    TEST_ASSERT_TRUE(out1 != out2);

    TEST_ASSERT_TRUE(storyMgr.createFreshRunnerWithSeed(12345));
    std::string outSeedA;
    while (storyMgr.runner()->can_continue()) {
      outSeedA += storyMgr.runner()->getline_alloc();
      outSeedA += "\n";
    }

    TEST_ASSERT_TRUE(storyMgr.createFreshRunnerWithSeed(12345));
    std::string outSeedB;
    while (storyMgr.runner()->can_continue()) {
      outSeedB += storyMgr.runner()->getline_alloc();
      outSeedB += "\n";
    }
    TEST_ASSERT_EQUAL_STRING(outSeedA.c_str(), outSeedB.c_str());
  }
}

void test_checkpoint_tag_parsing(void) {
  std::string title;
  TEST_ASSERT_TRUE(InkEngine::parseCheckpointTag("CHECKPOINT", title));
  TEST_ASSERT_EQUAL_STRING("", title.c_str());

  TEST_ASSERT_TRUE(InkEngine::parseCheckpointTag("CHECKPOINT Room Service", title));
  TEST_ASSERT_EQUAL_STRING("Room Service", title.c_str());

  TEST_ASSERT_TRUE(InkEngine::parseCheckpointTag("CHECKPOINT: The Hotel Thiz", title));
  TEST_ASSERT_EQUAL_STRING("The Hotel Thiz", title.c_str());

  TEST_ASSERT_TRUE(InkEngine::parseCheckpointTag("CHAPTER 1: Awakening", title));
  TEST_ASSERT_EQUAL_STRING("1: Awakening", title.c_str());

  TEST_ASSERT_TRUE(InkEngine::parseCheckpointTag("CHAPTER: Escape", title));
  TEST_ASSERT_EQUAL_STRING("Escape", title.c_str());

  TEST_ASSERT_TRUE(InkEngine::parseCheckpointTag("  checkpoint : Spaced  ", title));
  TEST_ASSERT_EQUAL_STRING("Spaced", title.c_str());

  TEST_ASSERT_FALSE(InkEngine::parseCheckpointTag("IMAGE: /pic.png", title));
  TEST_ASSERT_FALSE(InkEngine::parseCheckpointTag("OTHER_TAG", title));
  TEST_ASSERT_FALSE(InkEngine::parseCheckpointTag(nullptr, title));
}


void test_story_menu_full_screenshot(void) {
  TestDisplay display;
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);

  display.clear();
  display.renderer.drawText(10, 50, 100, "Background text...");

  std::vector<std::string> items = {"Save and exit",
                                    "Rewind to last checkpoint", "Rewind to...",
                                    "Restart story"};

  MenuModalWidget::show(display, input, &widget, "Story Menu", items, 2);

  saveBMP("test/golden/test_story_menu_full.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_story_menu_no_checkpoints_screenshot(void) {
  TestDisplay display;
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);

  display.clear();
  display.renderer.drawText(10, 50, 100, "Background text...");

  std::vector<std::string> items = {"Save and exit", "Restart story"};

  MenuModalWidget::show(display, input, &widget, "Story Menu", items, 0);

  saveBMP("test/golden/test_story_menu_no_checkpoints.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_rewind_to_submenu_screenshot(void) {
  TestDisplay display;
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);

  display.clear();
  display.renderer.drawText(10, 50, 100, "Background text...");

  std::vector<std::string> items = {
      "The Plan", "The Heist", "The Twist",
      "The Second Twist Where It Turns Out It Was All Part Of The Plan In The "
      "First Place"};

  MenuModalWidget::show(display, input, &widget, "Rewind to...", items, 3);

  saveBMP("test/golden/test_rewind_to_submenu.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_confirm_restart_modal_screenshot(void) {
  TestDisplay display;
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);

  display.clear();
  display.renderer.drawText(10, 50, 100, "Background text...");

  ModalDialogWidget::show(
      display, input, &widget, "Confirm Restart",
      "Are you sure you\nwant to restart ?\nProgress will be lost");

  saveBMP("test/golden/test_confirm_restart_modal.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_menu_modal_pagination_and_sizing(void) {
  TestDisplay display;
  QueueMockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);

  std::vector<std::string> items = {"Option 1", "Option 2", "Option 3",
                                    "Option 4", "Option 5", "Option 6"};

  // Show page 0 first to record height
  int outW1 = 0, outH1 = 0;
  MockInput quitInput;
  MenuModalWidget::show(display, quitInput, &widget, "Test Menu", items, 0,
                        nullptr, 0, 0, false, &outW1, &outH1);

  // Now test touch down arrow -> next page -> tap option 5
  input.pushTap(240, 550); // tap down arrow (Y in [515..579])
  input.pushTap(240, 350); // tap Option 5 on page 2 (Y in [323..387])

  int outW2 = 0, outH2 = 0;
  int selected =
      MenuModalWidget::show(display, input, &widget, "Test Menu", items, 0,
                            nullptr, 0, 0, false, &outW2, &outH2);

  TEST_ASSERT_EQUAL(4, selected); // Option 5 is index 4
  TEST_ASSERT_TRUE_MESSAGE(outH2 >= outH1,
                           "Modal height must not shrink on page 2");
}

void test_menu_modal_touch_page_up(void) {
  TestDisplay display;
  QueueMockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);

  std::vector<std::string> items = {"Option 1", "Option 2", "Option 3",
                                    "Option 4", "Option 5", "Option 6"};

  // Start on page 1 (index 5)
  input.pushTap(240, 350); // tap up arrow (Y in [323..387]) -> goes to page 0
  input.pushTap(240, 290); // tap Option 1 on page 0 (Y in [259..323])

  int selected = MenuModalWidget::show(display, input, &widget, "Test Menu",
                                       items, 5, nullptr, 0, 0, false);
  TEST_ASSERT_EQUAL(0, selected); // Option 1 is index 0
}

void test_menu_modal_paginated_screenshot(void) {
  TestDisplay display;
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);

  display.clear();
  display.renderer.drawText(10, 50, 100, "Background text...");

  std::vector<std::string> items = {
      "Chapter 1: The Beginning",  "Chapter 2: The Journey",
      "Chapter 3: The Conflict",   "Chapter 4: The Climax",
      "Chapter 5: The Resolution", "Chapter 6: Epilogue"};

  MenuModalWidget::show(display, input, &widget, "Chapters", items, 0);

  saveBMP("test/golden/test_menu_modal_paginated.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_ink_display_manager_choice_overflow(void) {
  TestDisplay display;
  StoryMetadata meta;
  AppSettings settings = AppSettings::defaults();
  settings.touchChoicesEnabled = true;
  settings.touchScrollEnabled = true;

  InkDisplayManager dm(display);
  dm.applySettings(settings);
  dm.resolveAndApplyFont(meta, "story", "");

  // Add 15 narrative lines so choices overflow below the 800px screen
  for (int i = 0; i < 15; ++i) {
    WrappedLine line;
    line.block.addRun(
        "Narrative line of sufficient length to fill some vertical space.",
        EpdFontFamily::REGULAR);
    dm.addWrappedLine(line);
  }

  std::vector<std::string> choices = {
      "Choice 1: Explore the ancient ruins on the hill",
      "Choice 2: Speak with the mysterious traveller",
      "Choice 3: Rest near the campfire until morning",
      "Choice 4: Venture into the dark and winding cave",
      "Choice 5: Consult your old leather journal",
      "Choice 6: Turn back toward the village gates"};

  dm.setupTestChoices(choices);
  dm.revealChoices();

  // Verify that total content height exceeds the screen and requires scrolling
  TEST_ASSERT_TRUE_MESSAGE(dm.getMaxScrollY() > 0,
                           "Document should require scrolling");

  // Before scrolling (at top)
  dm.setScrollY(0);
  TEST_ASSERT_FALSE_MESSAGE(
      dm.isChoicesVisible(),
      "Choices at the end should not be fully visible when scrollY is 0");

  // Verify first choice (index 0) is on screen and selectable before scrolling
  int hitTopChoice = -1;
  for (int y = 0; y < display.getHeight(); y++) {
    if (dm.getChoiceIndexAtY(y) == 0) {
      hitTopChoice = 0;
      break;
    }
  }
  TEST_ASSERT_EQUAL_MESSAGE(
      0, hitTopChoice,
      "First choice should be reachable on screen before scrolling");

  // Verify last choice (index 5) is NOT on screen before scrolling
  bool lastChoiceOnScreenBefore = false;
  for (int y = 0; y < display.getHeight(); y++) {
    if (dm.getChoiceIndexAtY(y) == 5) {
      lastChoiceOnScreenBefore = true;
      break;
    }
  }
  TEST_ASSERT_FALSE_MESSAGE(
      lastChoiceOnScreenBefore,
      "Last choice must not be on screen before scrolling down");

  // Scroll down to the bottom (as triggered by down arrow / scroll action)
  dm.setScrollToBottom();
  TEST_ASSERT_TRUE_MESSAGE(
      dm.isChoicesVisible(),
      "Choices should be visible after scrolling to bottom");
  TEST_ASSERT_EQUAL(dm.getMaxScrollY(), dm.getScrollY());

  // Bottom choice (Choice 6, index 5) should now be on screen and selectable
  int hitBottomChoice = -1;
  for (int y = 0; y < display.getHeight(); y++) {
    if (dm.getChoiceIndexAtY(y) == 5) {
      hitBottomChoice = 5;
      break;
    }
  }
  TEST_ASSERT_EQUAL_MESSAGE(
      5, hitBottomChoice,
      "Last choice should be selectable after scrolling down");
}

void test_ink_display_manager_ten_choices(void) {
  TestDisplay display;
  StoryMetadata meta;
  AppSettings settings = AppSettings::defaults();
  settings.touchChoicesEnabled = false;
  settings.touchScrollEnabled = false;

  InkDisplayManager dm(display);
  dm.applySettings(settings);
  dm.resolveAndApplyFont(meta, "story", "");

  WrappedLine line;
  line.block.addRun("Choose digit 1:", EpdFontFamily::REGULAR);
  dm.addWrappedLine(line);

  std::vector<std::string> digits = {"0", "1", "2", "3", "4", "5", "6", "7", "8", "9"};
  dm.setupTestChoices(digits);
  dm.revealChoices();

  TEST_ASSERT_EQUAL_MESSAGE(10, dm.getNumChoices(), "All 10 choices must be stored");

  // In button mode on an 800px screen, 1 short line + 10 choices fit completely without scroll
  TEST_ASSERT_EQUAL_MESSAGE(0, dm.getMaxScrollY(), "10 short choices should fit on 800px screen without scrolling");

  // Verify all 10 choices can be hit-tested on screen
  for (int i = 0; i < 10; ++i) {
    bool found = false;
    for (int y = 0; y < display.getHeight(); ++y) {
      if (dm.getChoiceIndexAtY(y) == i) {
        found = true;
        break;
      }
    }
    TEST_ASSERT_TRUE_MESSAGE(found, "Choice index should be selectable on screen");
  }

  // Switch to touch mode (min choice height 64px) -> document exceeds 800px
  settings.touchChoicesEnabled = true;
  settings.touchScrollEnabled = true;
  dm.applySettings(settings);
  dm.setupTestChoices(digits);
  dm.revealChoices();

  TEST_ASSERT_TRUE_MESSAGE(dm.getMaxScrollY() > 0, "Touch mode choices should require scrolling");

  // Choice 9 should be scrolled into view when selected
  dm.setSelectedChoice(9);
  dm.scrollToSelectedChoice();
  bool found9 = false;
  for (int y = 0; y < display.getHeight(); ++y) {
    if (dm.getChoiceIndexAtY(y) == 9) {
      found9 = true;
      break;
    }
  }
  TEST_ASSERT_TRUE_MESSAGE(found9, "Choice 9 must be visible after scrolling to it");

  // Wrapping back to choice 0 should scroll choice 0 back into view
  dm.setSelectedChoice(0);
  dm.scrollToSelectedChoice();
  bool found0 = false;
  for (int y = 0; y < display.getHeight(); ++y) {
    if (dm.getChoiceIndexAtY(y) == 0) {
      found0 = true;
      break;
    }
  }
  TEST_ASSERT_TRUE_MESSAGE(found0, "Choice 0 must be visible after scrolling to it");

  // Clear choices
  dm.clearChoices();
  TEST_ASSERT_EQUAL(0, dm.getNumChoices());
}

void test_scroll_short_turns_continuous(void) {
  TestDisplay display(480, 800);
  SDLStorage storage;
  InkStoryManager story(storage);
  StoryMetadata meta;
  AppSettings settings = AppSettings::defaults();
  settings.marginPx = 16;

  InkDisplayManager dm(display);
  dm.applySettings(settings);
  dm.resolveAndApplyFont(meta, "story", "");

  // 25 old (halftoned) lines from previous turns
  for (int i = 0; i < 25; ++i) {
    WrappedLine line;
    line.isOld = true;
    line.endOfParagraph = (i % 4 == 3);
    char buf[64];
    snprintf(buf, sizeof(buf), "Earlier scene line %02d (history).", i);
    line.block.addRun(buf, EpdFontFamily::REGULAR);
    dm.addWrappedLine(line);
  }

  // Short new turn: 3 new lines + 3 choices
  for (int i = 0; i < 3; ++i) {
    WrappedLine line;
    line.isOld = false;
    line.endOfParagraph = (i == 2);
    char buf[64];
    snprintf(buf, sizeof(buf), "Guard dialogue line %d.", i + 1);
    line.block.addRun(buf, EpdFontFamily::REGULAR);
    dm.addWrappedLine(line);
  }

  std::vector<std::string> choices = {
      "Show your travel papers",
      "Offer a silver coin",
      "Walk away quietly"};
  dm.setupTestChoices(choices);
  dm.setChoicesRevealed(false);
  dm.doAutoScroll(3, false);

  // Short turn must keep continuous bottom-pinned feed (scrollY < oldLinesHeight
  // so halftoned context appears above the new lines).
  int oldH = dm.getOldLinesHeight();
  int expectedBottomPinned = std::max(
      0, dm.getNarrativeHeight() + dm.getIndicatorHeight() - dm.getAvailableHeight());
  TEST_ASSERT_TRUE_MESSAGE(dm.getScrollY() < oldH,
                           "Short turn should show halftoned history above new lines");
  TEST_ASSERT_EQUAL(expectedBottomPinned, dm.getScrollY());
  TEST_ASSERT_TRUE_MESSAGE(dm.isNarrativeEndReached(),
                           "Short turn should reach narrative end immediately");

  int refresh = 0;
  dm.redraw(story, settings, refresh);
  saveBMP("test/golden/test_scroll_short_turn.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());

  // Pressing DOWN/pageDown reveals choices while keeping the 3 new lines visible
  dm.pageDown();
  TEST_ASSERT_TRUE(dm.isChoicesRevealed());
  TEST_ASSERT_TRUE(dm.isAllChoicesVisible());
  TEST_ASSERT_TRUE(dm.isChoicesVisible());
  TEST_ASSERT_TRUE(dm.isSelectedChoiceVisible());
  TEST_ASSERT_TRUE_MESSAGE(dm.getScrollY() <= oldH,
                           "Revealing choices on short turn must keep current turn visible");

  dm.redraw(story, settings, refresh);
  saveBMP("test/golden/test_scroll_short_turn_choices.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());

  // Scroll UP all the way to the top of history, then back DOWN to choices
  int safety = 0;
  while (dm.getScrollY() > 0 && safety++ < 20) {
    int before = dm.getScrollY();
    dm.pageUp();
    TEST_ASSERT_TRUE_MESSAGE(dm.getScrollY() < before, "pageUp must decrease scrollY");
  }
  TEST_ASSERT_EQUAL(0, dm.getScrollY());
  TEST_ASSERT_FALSE(dm.isAnyChoiceVisible());

  safety = 0;
  while (!dm.isAllChoicesVisible() && safety++ < 20) {
    int before = dm.getScrollY();
    dm.pageDown();
    TEST_ASSERT_TRUE_MESSAGE(dm.getScrollY() > before, "pageDown must advance scrollY");
  }
  TEST_ASSERT_TRUE(dm.isAllChoicesVisible());
}

void test_scroll_long_turn_roundtrip(void) {
  TestDisplay display(480, 800);
  SDLStorage storage;
  InkStoryManager story(storage);
  StoryMetadata meta;
  AppSettings settings = AppSettings::defaults();
  settings.marginPx = 16;

  InkDisplayManager dm(display);
  dm.applySettings(settings);
  dm.resolveAndApplyFont(meta, "story", "");

  // 10 old lines from previous turn
  for (int i = 0; i < 10; ++i) {
    WrappedLine line;
    line.isOld = true;
    line.endOfParagraph = (i == 9);
    char buf[64];
    snprintf(buf, sizeof(buf), "Previous turn line %02d.", i);
    line.block.addRun(buf, EpdFontFamily::REGULAR);
    dm.addWrappedLine(line);
  }

  // 65 new lines (multi-page turn, ~3 screens)
  for (int i = 0; i < 65; ++i) {
    WrappedLine line;
    line.isOld = false;
    line.endOfParagraph = (i % 5 == 4);
    char buf[64];
    snprintf(buf, sizeof(buf), "Cavern passage line %02d.", i);
    line.block.addRun(buf, EpdFontFamily::REGULAR);
    dm.addWrappedLine(line);
  }

  std::vector<std::string> choices = {
      "Descend the spiral stairs",
      "Inspect the glowing lichen",
      "Return to the surface"};
  dm.setupTestChoices(choices);
  dm.setChoicesRevealed(false);
  dm.doAutoScroll(65, false);

  int oldH = dm.getOldLinesHeight();
  TEST_ASSERT_EQUAL_MESSAGE(oldH, dm.getScrollY(),
                            "Multi-page turn must start cleanly at the first new line");
  TEST_ASSERT_FALSE(dm.isNarrativeEndReached());

  int refresh = 0;
  dm.redraw(story, settings, refresh);
  saveBMP("test/golden/test_scroll_long_page1.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());

  // Walk forward page-by-page verifying zero repeat and zero dropped lines
  std::vector<int> visited;
  visited.push_back(dm.getScrollY());
  std::vector<int> offsets = dm.getLineStartOffsets();
  int avail = dm.getAvailableHeight();
  int lineH = display.renderer.getLineHeight(1);

  int pageIdx = 1;
  while (!dm.isChoicesRevealed() && pageIdx < 15) {
    int curScroll = dm.getScrollY();
    bool wasAtEnd = dm.isNarrativeEndReached();

    // Find first line NOT fully drawn on this page
    int expectedNext = -1;
    if (!wasAtEnd) {
      for (size_t i = 0; i < dm.getHistorySize(); ++i) {
        if (offsets[i] + lineH > curScroll + avail) {
          expectedNext = offsets[i];
          break;
        }
      }
    }

    dm.pageDown();
    if (!wasAtEnd) {
      TEST_ASSERT_FALSE(dm.isChoicesRevealed());
      TEST_ASSERT_EQUAL_MESSAGE(expectedNext, dm.getScrollY(),
                                "Prose pageDown must ALWAYS land on the exact next unread line (zero repeat)");
      visited.push_back(dm.getScrollY());
      if (pageIdx == 1) {
        dm.redraw(story, settings, refresh);
        saveBMP("test/golden/test_scroll_long_page2.bmp", display.eink.getFrameBuffer(),
                display.getWidth(), display.getHeight());
      }
    } else {
      TEST_ASSERT_TRUE(dm.isChoicesRevealed());
      if (dm.getScrollY() != curScroll) {
        visited.push_back(dm.getScrollY());
      }
    }
    pageIdx++;
  }

  TEST_ASSERT_TRUE(dm.isChoicesRevealed());
  TEST_ASSERT_TRUE(dm.isAllChoicesVisible());
  TEST_ASSERT_TRUE(dm.isChoicesVisible());
  TEST_ASSERT_TRUE(visited.size() >= 3);

  dm.redraw(story, settings, refresh);
  saveBMP("test/golden/test_scroll_long_choices.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());

  // Exact DOWN -> UP round-trip back to Page 1 (oldH)
  for (int i = static_cast<int>(visited.size()) - 2; i >= 0; --i) {
    dm.pageUp();
    TEST_ASSERT_EQUAL_MESSAGE(visited[i], dm.getScrollY(),
                              "pageUp must return to exact previously visited page");
  }
  TEST_ASSERT_EQUAL(oldH, dm.getScrollY());

  // One more pageUp (now pageHistory is empty) enters old halftoned history cleanly
  dm.pageUp();
  TEST_ASSERT_EQUAL(0, dm.getScrollY());

  // Page forward again from 0 back down to choices
  int steps = 0;
  while (!dm.isAllChoicesVisible() && steps++ < 15) {
    int before = dm.getScrollY();
    dm.pageDown();
    TEST_ASSERT_TRUE(dm.getScrollY() > before);
  }
  TEST_ASSERT_TRUE(dm.isAllChoicesVisible());

  // Verify a full 1-page turn + 1 choice ("Begin your journey.") stays bottom-pinned
  // (no lonely blank page) AND a short Turn 2 never scrolls backward!
  dm.clearHistory();
  for (int i = 0; i < 18; ++i) {
    WrappedLine line;
    line.isOld = false;
    line.endOfParagraph = (i == 5 || i == 17);
    char buf[64];
    snprintf(buf, sizeof(buf), "Intro passage line %02d.", i);
    line.block.addRun(buf, EpdFontFamily::REGULAR);
    dm.addWrappedLine(line);
  }
  dm.setupTestChoices({"Begin your journey."});
  dm.setChoicesRevealed(false);
  dm.doAutoScroll(18, false);
  TEST_ASSERT_TRUE(dm.isNarrativeEndReached());

  dm.pageDown(); // Reveals single choice bottom-pinned (keeps intro context above!)
  TEST_ASSERT_TRUE(dm.isChoicesRevealed());
  TEST_ASSERT_TRUE(dm.isAllChoicesVisible());
  int turn1RevealScroll = dm.getScrollY();
  TEST_ASSERT_TRUE_MESSAGE(turn1RevealScroll < dm.getNarrativeHeight() / 2,
                           "Revealing 1 choice after 1-page intro must stay bottom-pinned, not jump to blank page");

  dm.redraw(story, settings, refresh);
  saveBMP("test/golden/test_scroll_single_choice_no_blank.bmp",
          display.eink.getFrameBuffer(), display.getWidth(), display.getHeight());

  // Turn 2: mark old, add 3 short lines -> scrollY must move forward (>= turn1RevealScroll), NEVER backward!
  dm.markHistoryOld();
  for (int i = 0; i < 3; ++i) {
    WrappedLine line;
    line.isOld = false;
    line.endOfParagraph = (i == 2);
    char buf[64];
    snprintf(buf, sizeof(buf), "Your stats are rolled: line %d.", i + 1);
    line.block.addRun(buf, EpdFontFamily::REGULAR);
    dm.addWrappedLine(line);
  }
  dm.setupTestChoices({"Keep stats", "Reroll stats"});
  dm.setChoicesRevealed(false);
  dm.doAutoScroll(3, false);
  TEST_ASSERT_TRUE_MESSAGE(dm.getScrollY() >= turn1RevealScroll,
                           "Short Turn 2 must scroll monotonically forward, never backward");

  // Verify a 1.5-page prose turn (e.g. 26 lines): Page 2 MUST start at the exact
  // next unread line after Page 1's bottom line (zero repeat!), reveal choices
  // cleanly in-place below the prose, and a short next turn appends in-place
  // without scrolling backward.
  dm.clearHistory();
  for (int i = 0; i < 26; ++i) {
    WrappedLine line;
    line.isOld = false;
    line.endOfParagraph = (i == 10 || i == 20 || i == 25);
    char buf[64];
    snprintf(buf, sizeof(buf), "Prose continuity line %02d.", i);
    line.block.addRun(buf, EpdFontFamily::REGULAR);
    dm.addWrappedLine(line);
  }
  dm.setupTestChoices({"Use Sixth Sense", "Take the right path", "Follow the left track"});
  dm.setChoicesRevealed(false);
  dm.doAutoScroll(26, false);
  TEST_ASSERT_EQUAL(0, dm.getScrollY());
  TEST_ASSERT_FALSE(dm.isNarrativeEndReached());

  std::vector<int> pOffsets = dm.getLineStartOffsets();
  int expectedPage2Top = -1;
  for (size_t i = 0; i < dm.getHistorySize(); ++i) {
    if (pOffsets[i] + lineH > avail) {
      expectedPage2Top = pOffsets[i];
      break;
    }
  }
  TEST_ASSERT_TRUE(expectedPage2Top > 0);

  dm.pageDown();
  TEST_ASSERT_EQUAL_MESSAGE(expectedPage2Top, dm.getScrollY(),
                            "1.5-page prose turn Page 2 must start at the exact next unread line");
  TEST_ASSERT_TRUE(dm.isNarrativeEndReached());

  // Choices fit below the remaining lines on Page 2 -> reveal in-place (zero jump)
  dm.pageDown();
  TEST_ASSERT_TRUE(dm.isChoicesRevealed());
  TEST_ASSERT_TRUE(dm.isAllChoicesVisible());
  TEST_ASSERT_EQUAL_MESSAGE(expectedPage2Top, dm.getScrollY(),
                            "Choices fitting on short final prose page must reveal in-place");

  // Short Turn 2 following that short final prose page must NEVER scroll backward
  dm.markHistoryOld();
  for (int i = 0; i < 3; ++i) {
    WrappedLine line;
    line.isOld = false;
    line.endOfParagraph = (i == 2);
    char buf[64];
    snprintf(buf, sizeof(buf), "Follow-up short turn line %d.", i + 1);
    line.block.addRun(buf, EpdFontFamily::REGULAR);
    dm.addWrappedLine(line);
  }
  dm.setupTestChoices({"Continue"});
  dm.setChoicesRevealed(false);
  dm.doAutoScroll(3, false);
  TEST_ASSERT_TRUE_MESSAGE(dm.getScrollY() >= expectedPage2Top,
                           "Short Turn 2 after short final prose page must never scroll backward");
}

void test_scroll_image_partial_and_full_snap(void) {
  TestDisplay display(480, 800);
  SDLStorage storage;
  InkStoryManager story(storage);
  StoryMetadata meta;
  AppSettings settings = AppSettings::defaults();
  settings.marginPx = 16;

  InkDisplayManager dm(display);
  dm.applySettings(settings);
  dm.resolveAndApplyFont(meta, "story", "");

  // 6 lines before image (~220px), then a 600px image (fits on 768px viewport),
  // then 12 lines after image + 3 choices.
  for (int i = 0; i < 6; ++i) {
    WrappedLine line;
    line.isOld = false;
    line.endOfParagraph = (i == 5);
    char buf[64];
    snprintf(buf, sizeof(buf), "Before illustration line %d.", i + 1);
    line.block.addRun(buf, EpdFontFamily::REGULAR);
    dm.addWrappedLine(line);
  }
  WrappedLine img;
  img.isImage = true;
  img.imagePath = "wizard.bin";
  img.imageHeight = 600;
  img.endOfParagraph = true;
  dm.addWrappedLine(img);

  for (int i = 0; i < 12; ++i) {
    WrappedLine line;
    line.isOld = false;
    line.endOfParagraph = (i == 11);
    char buf[64];
    snprintf(buf, sizeof(buf), "After illustration line %02d.", i + 1);
    line.block.addRun(buf, EpdFontFamily::REGULAR);
    dm.addWrappedLine(line);
  }

  dm.setupTestChoices({"Shout a warning", "Attack the Giak", "Run back"});
  dm.setChoicesRevealed(false);
  dm.doAutoScroll(19, false);

  std::vector<int> offsets = dm.getLineStartOffsets();
  int imgTop = offsets[6];
  int imgBottom = imgTop + 600;
  int avail = dm.getAvailableHeight();

  // Page 1: starts at 0; top portion of image is visible (not empty white void)
  TEST_ASSERT_EQUAL(0, dm.getScrollY());
  TEST_ASSERT_TRUE(imgTop < avail && imgBottom > avail);

  int refresh = 0;
  dm.redraw(story, settings, refresh);
  saveBMP("test/golden/test_scroll_image_page1.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());

  // Page 2: pageDown MUST snap the image to top so 100% of the image is visible uncropped!
  dm.pageDown();
  TEST_ASSERT_EQUAL_MESSAGE(imgTop, dm.getScrollY(),
                            "pageDown must snap bottom-clipped image to viewport top");
  TEST_ASSERT_TRUE_MESSAGE(dm.getScrollY() <= imgTop && imgBottom <= dm.getScrollY() + avail,
                           "Entire image must be visible uncropped on Page 2");

  dm.redraw(story, settings, refresh);
  saveBMP("test/golden/test_scroll_image_page2_full.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());

  // Page UP returns cleanly to Page 1 (0)
  dm.pageUp();
  TEST_ASSERT_EQUAL(0, dm.getScrollY());

  // Also test image directly before choices (no post-image text):
  // pageDown still guarantees a step where 100% of the image is visible uncropped.
  dm.clearHistory();
  for (int i = 0; i < 6; ++i) {
    WrappedLine line;
    line.isOld = false;
    line.endOfParagraph = (i == 5);
    char buf[64];
    snprintf(buf, sizeof(buf), "Lead-in line %d before plate.", i + 1);
    line.block.addRun(buf, EpdFontFamily::REGULAR);
    dm.addWrappedLine(line);
  }
  dm.addWrappedLine(img);
  dm.setupTestChoices({"Shout a warning", "Attack the Giak", "Run back"});
  dm.setChoicesRevealed(false);
  dm.doAutoScroll(7, false);

  offsets = dm.getLineStartOffsets();
  imgTop = offsets[6];
  imgBottom = imgTop + 600;

  TEST_ASSERT_EQUAL(0, dm.getScrollY());
  TEST_ASSERT_FALSE(dm.isNarrativeEndReached());

  dm.pageDown();
  TEST_ASSERT_FALSE(dm.isChoicesRevealed());
  TEST_ASSERT_TRUE_MESSAGE(dm.getScrollY() <= imgTop && imgBottom <= dm.getScrollY() + avail,
                           "Image right before choices must still get a 100% uncropped view");
  TEST_ASSERT_TRUE(dm.isNarrativeEndReached());

  // Next pageDown reveals choices cleanly bottom-pinned (no blank screen)
  dm.pageDown();
  TEST_ASSERT_TRUE(dm.isChoicesRevealed());
  TEST_ASSERT_TRUE(dm.isAllChoicesVisible());
  int expectedImgChoicesScroll = std::max(
      0, dm.getNarrativeHeight() + dm.getChoicesHeight() - avail);
  TEST_ASSERT_EQUAL(expectedImgChoicesScroll, dm.getScrollY());
}

void test_offscreen_choice_navigation_and_confirm(void) {
  TestDisplay display(480, 800);
  QueueMockInput input;
  SDLStorage storage;
  InkEngine engine(display, input, storage);

  AppSettings settings = AppSettings::defaults();
  settings.marginPx = 16;
  settings.touchChoicesEnabled = false;
  settings.touchScrollEnabled = true;
  engine.applySettings(settings);

  StoryMetadata meta;
  InkDisplayManager &dm = engine.getDisplayManager();
  dm.resolveAndApplyFont(meta, "story", "");

  for (int i = 0; i < 65; ++i) {
    WrappedLine line;
    line.isOld = (i < 20);
    char buf[64];
    snprintf(buf, sizeof(buf), "Story line %02d for navigation test.", i);
    line.block.addRun(buf, EpdFontFamily::REGULAR);
    dm.addWrappedLine(line);
  }

  std::vector<std::string> choices = {"Choice A", "Choice B", "Choice C"};
  dm.setupTestChoices(choices);
  dm.setChoicesRevealed(true);
  dm.updateMaxScrollY();
  dm.scrollToChoices();
  engine.setState(InkEngine::State::WAITING_INPUT);

  TEST_ASSERT_TRUE(dm.isAnyChoiceVisible());
  TEST_ASSERT_TRUE(dm.isSelectedChoiceVisible());
  TEST_ASSERT_EQUAL(0, dm.getSelectedChoice());

  // Scroll up to top of document so choices are completely off-screen
  dm.setScrollY(0);
  TEST_ASSERT_FALSE(dm.isAnyChoiceVisible());
  TEST_ASSERT_FALSE(dm.isSelectedChoiceVisible());

  // DOWN while choices are off-screen must page DOWN gradually (not jump to choices or change selection)
  input.push(ButtonEvent::DOWN);
  engine.update();
  TEST_ASSERT_TRUE_MESSAGE(dm.getScrollY() > 0, "DOWN should page down gradually");
  TEST_ASSERT_FALSE_MESSAGE(dm.isAnyChoiceVisible(), "One DOWN page from top should still be in narrative");
  TEST_ASSERT_EQUAL(0, dm.getSelectedChoice());

  // UP while choices are off-screen must page UP (back to 0)
  input.push(ButtonEvent::UP);
  engine.update();
  TEST_ASSERT_EQUAL(0, dm.getScrollY());
  TEST_ASSERT_EQUAL(0, dm.getSelectedChoice());

  // CONFIRM while choices are off-screen must jump straight back to choices WITHOUT activating
  input.push(ButtonEvent::CONFIRM);
  engine.update();
  TEST_ASSERT_TRUE_MESSAGE(dm.isSelectedChoiceVisible(),
                           "CONFIRM off-screen must jump back to the choice list");
  TEST_ASSERT_TRUE(dm.isAnyChoiceVisible());
  TEST_ASSERT_EQUAL_MESSAGE(InkEngine::State::WAITING_INPUT, engine.getState(),
                            "CONFIRM off-screen must NOT activate the choice");
  TEST_ASSERT_EQUAL(0, dm.getSelectedChoice());

  // Now test extra-long touch choice list where Choice 10 is selected,
  // user swipes up so Choice 0 is visible (isAnyChoiceVisible == true)
  // while Choice 10 is off-screen (isSelectedChoiceVisible == false):
  // CONFIRM must scroll Choice 10 into view WITHOUT activating it!
  settings.touchChoicesEnabled = true;
  engine.applySettings(settings);
  std::vector<std::string> manyChoices;
  for (int i = 0; i < 14; ++i) {
    char buf[48];
    snprintf(buf, sizeof(buf), "Tall touch choice #%02d", i);
    manyChoices.push_back(buf);
  }
  dm.setupTestChoices(manyChoices);
  dm.setChoicesRevealed(true);
  dm.updateMaxScrollY();
  dm.setSelectedChoice(12);
  dm.scrollToChoices();
  TEST_ASSERT_TRUE(dm.isSelectedChoiceVisible());

  // Scroll up to top of choices (Choice 0 visible, Choice 12 off bottom)
  dm.setScrollY(dm.getNarrativeHeight());
  TEST_ASSERT_TRUE(dm.isAnyChoiceVisible());
  TEST_ASSERT_FALSE(dm.isSelectedChoiceVisible());

  input.push(ButtonEvent::CONFIRM);
  engine.update();
  TEST_ASSERT_TRUE_MESSAGE(dm.isSelectedChoiceVisible(),
                           "CONFIRM must bring off-screen selected choice into view");
  TEST_ASSERT_EQUAL_MESSAGE(InkEngine::State::WAITING_INPUT, engine.getState(),
                            "CONFIRM must NOT activate off-screen selected choice");
}

void test_scroll_extra_long_choices(void) {
  TestDisplay display(480, 800);
  SDLStorage storage;
  InkStoryManager story(storage);
  StoryMetadata meta;
  AppSettings settings = AppSettings::defaults();
  settings.marginPx = 16;
  settings.touchChoicesEnabled = true;
  settings.touchScrollEnabled = true;

  InkDisplayManager dm(display);
  dm.applySettings(settings);
  dm.resolveAndApplyFont(meta, "story", "");

  for (int i = 0; i < 18; ++i) {
    WrappedLine line;
    line.isOld = false;
    char buf[64];
    snprintf(buf, sizeof(buf), "Narrative before tall choice list line %02d.", i);
    line.block.addRun(buf, EpdFontFamily::REGULAR);
    dm.addWrappedLine(line);
  }

  std::vector<std::string> choices;
  for (int i = 0; i < 14; ++i) {
    char buf[96];
    if (i % 3 == 0) {
      snprintf(buf, sizeof(buf),
               "Option %02d: A much longer multi-line choice description that wraps cleanly across lines",
               i + 1);
    } else {
      snprintf(buf, sizeof(buf), "Option %02d: Inspect item %d", i + 1, i + 1);
    }
    choices.push_back(buf);
  }

  dm.setupTestChoices(choices);
  dm.setChoicesRevealed(false);
  dm.doAutoScroll(18, false);
  dm.revealChoices();

  // Tall choice list must open at narrativeEnd with Choice 0 visible at the top
  // and down-triangle indicator active (!isChoicesVisible)
  TEST_ASSERT_EQUAL(dm.getNarrativeHeight(), dm.getScrollY());
  TEST_ASSERT_TRUE(dm.isSelectedChoiceVisible());
  TEST_ASSERT_FALSE(dm.isAllChoicesVisible());
  TEST_ASSERT_FALSE(dm.isChoicesVisible());

  int refresh = 0;
  dm.redraw(story, settings, refresh);
  saveBMP("test/golden/test_scroll_long_choices_top.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());

  // Navigate through all 14 choices: every selected choice must be visible and hit-testable
  for (int i = 0; i < 14; ++i) {
    dm.setSelectedChoice(i);
    dm.scrollToSelectedChoice();
    TEST_ASSERT_TRUE_MESSAGE(dm.isSelectedChoiceVisible(),
                             "Selected choice must stay visible while navigating tall list");
    bool hit = false;
    for (int y = 0; y < display.getHeight(); ++y) {
      if (dm.getChoiceIndexAtY(y) == i) {
        hit = true;
        break;
      }
    }
    TEST_ASSERT_TRUE_MESSAGE(hit, "Selected choice must be hit-testable on screen");
  }
  TEST_ASSERT_TRUE(dm.isChoicesVisible());

  dm.redraw(story, settings, refresh);
  saveBMP("test/golden/test_scroll_long_choices_bottom.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());

  // Wrap back to Choice 0: must scroll cleanly back to top of choices
  dm.setSelectedChoice(0);
  dm.scrollToSelectedChoice();
  TEST_ASSERT_TRUE(dm.isSelectedChoiceVisible());
  TEST_ASSERT_EQUAL(dm.getNarrativeHeight(), dm.getScrollY());
}

void test_scroll_font_and_margin_change_preserves_history(void) {
  TestDisplay display(480, 800);
  StoryMetadata meta;
  AppSettings settings = AppSettings::defaults();
  strncpy(settings.storyFont, "sans-medium", sizeof(settings.storyFont) - 1);
  settings.overrideStoryFont = true;
  settings.marginPx = 16;
  settings.choiceFontIndex = 1;

  InkDisplayManager dm(display);
  dm.applySettings(settings);
  dm.resolveAndApplyFont(meta, "story", "");

  for (int i = 0; i < 40; ++i) {
    WrappedLine line;
    line.isOld = (i < 15);
    char buf[64];
    snprintf(buf, sizeof(buf), "History line %02d preserved across font changes.", i);
    line.block.addRun(buf, EpdFontFamily::REGULAR);
    dm.addWrappedLine(line);
  }
  dm.setupTestChoices({"Continue", "Inspect", "Rest", "Leave"});
  dm.setChoicesRevealed(true);
  dm.updateMaxScrollY();
  dm.setScrollY(0);
  dm.pageDown();
  TEST_ASSERT_TRUE(dm.getScrollY() > 0);

  // Switch to smaller font and larger margins
  strncpy(settings.storyFont, "sans-small", sizeof(settings.storyFont) - 1);
  settings.marginPx = 24;
  settings.choiceFontIndex = 0;
  dm.applySettings(settings);
  dm.resolveAndApplyFont(meta, "story", "");

  // Story text history MUST NOT be cleared
  TEST_ASSERT_EQUAL_MESSAGE(40, dm.getHistorySize(),
                            "Font/margin change must never clear story history");
  TEST_ASSERT_TRUE(dm.getScrollY() >= 0 && dm.getScrollY() <= dm.getMaxScrollY());

  // Paging up to 0 and down to choices must still work cleanly
  int guard = 0;
  while (dm.getScrollY() > 0 && guard++ < 20) {
    int before = dm.getScrollY();
    dm.pageUp();
    TEST_ASSERT_TRUE(dm.getScrollY() < before);
  }
  TEST_ASSERT_EQUAL(0, dm.getScrollY());

  guard = 0;
  while (!dm.isAllChoicesVisible() && guard++ < 20) {
    int before = dm.getScrollY();
    dm.pageDown();
    TEST_ASSERT_TRUE(dm.getScrollY() > before);
  }
  TEST_ASSERT_TRUE(dm.isAllChoicesVisible());

  // Switch to larger serif font and verify history still intact
  strncpy(settings.storyFont, "literata-medium", sizeof(settings.storyFont) - 1);
  settings.marginPx = 12;
  dm.applySettings(settings);
  dm.resolveAndApplyFont(meta, "story", "");
  TEST_ASSERT_EQUAL(40, dm.getHistorySize());
  TEST_ASSERT_TRUE(dm.getScrollY() >= 0 && dm.getScrollY() <= dm.getMaxScrollY());
}

void test_scroll_lazy_trim_preserves_turn_start(void) {
  TestDisplay display(480, 800);
  StoryMetadata meta;
  AppSettings settings = AppSettings::defaults();
  settings.marginPx = 16;

  InkDisplayManager dm(display);
  dm.applySettings(settings);
  dm.resolveAndApplyFont(meta, "story", "");

  // 30 old lines + 90 current-turn lines (exceeds no-PSRAM 50/75 steady state)
  for (int i = 0; i < 30; ++i) {
    WrappedLine line;
    line.isOld = true;
    char buf[48];
    snprintf(buf, sizeof(buf), "Old line %02d", i);
    line.block.addRun(buf, EpdFontFamily::REGULAR);
    dm.addWrappedLine(line);
  }
  for (int i = 0; i < 90; ++i) {
    WrappedLine line;
    line.isOld = false;
    char buf[48];
    snprintf(buf, sizeof(buf), "Turn line %02d", i);
    line.block.addRun(buf, EpdFontFamily::REGULAR);
    dm.addWrappedLine(line);
  }

  // trimOldHistory evicts all 30 old lines while keeping ALL 90 current-turn lines intact
  dm.trimOldHistory(50);
  TEST_ASSERT_EQUAL(90, dm.getHistorySize());
  TEST_ASSERT_EQUAL_STRING("Turn line 00", dm.getHistory().front().block.runs[0].text.c_str());

  dm.setupTestChoices({"Done"});
  dm.setChoicesRevealed(false);
  dm.doAutoScroll(90, false);
  TEST_ASSERT_EQUAL(0, dm.getScrollY());

  // Simulate paging down through the long turn with lazy trimScrolledAbove(50)
  int lineH = display.renderer.getLineHeight(1);
  int pages = 0;
  while (!dm.isChoicesRevealed() && pages++ < 20) {
    dm.pageDown();
    // Remember which line is currently at the top of the viewport before trimming
    size_t idxBefore = static_cast<size_t>(dm.getScrollY() / lineH);
    std::string topTextBefore =
        (idxBefore < dm.getHistorySize())
            ? dm.getHistory()[idxBefore].block.runs[0].text
            : "";

    dm.trimScrolledAbove(50);

    // Top visible line must stay identical (zero visual jump after eviction)
    if (!topTextBefore.empty()) {
      size_t idxAfter = static_cast<size_t>(dm.getScrollY() / lineH);
      TEST_ASSERT_TRUE(idxAfter < dm.getHistorySize());
      TEST_ASSERT_EQUAL_STRING(topTextBefore.c_str(),
                               dm.getHistory()[idxAfter].block.runs[0].text.c_str());
    }
  }

  TEST_ASSERT_TRUE(dm.isChoicesRevealed());
  // Scrolled-past lines should have been reclaimed back down to the target (50)
  TEST_ASSERT_EQUAL_MESSAGE(50, dm.getHistorySize(),
                            "trimScrolledAbove must reclaim scrolled-past lines down to target");

  // Paging up after trimming must stay non-negative and reach 0 cleanly
  int upGuard = 0;
  while (dm.getScrollY() > 0 && upGuard++ < 20) {
    dm.pageUp();
    TEST_ASSERT_TRUE(dm.getScrollY() >= 0);
  }
  TEST_ASSERT_EQUAL(0, dm.getScrollY());
}

void test_battery_widget_x3_screenshot(void) {
  TestDisplay display(528, 792);
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);

  display.clear();
  display.renderer.fillRect(0, 0, display.getWidth(), 40, true);
  widget.draw(display.getWidth() - widget.getWidth() - 8,
              (40 - widget.getHeight()) / 2, true);
  widget.draw(display.getWidth() - widget.getWidth() - 8,
              (40 - widget.getHeight()) / 2 + 40, false);
  saveBMP("test/golden/x3/test_battery_widget.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_library_x3_screenshot(void) {
  ensure_test_story_media();

  TestDisplay display(528, 792);
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();

  TestLibrary library(display, input, widget, nullptr /*frontlight*/, settings);
  library.run();

  saveBMP("test/golden/x3/test_library.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_library_with_epub_x3(void) {
  ensure_test_story_media();

  TestDisplay display(528, 792);
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();

  {
    BookEngine engine(display, input);
    engine.applySettings(settings);
    engine.loadBook("test/the-strange-case-of-dr-jekyll-and-mr-hyde.epub");
    engine.update(); // Generates thumb.bin
  }

  TestLibraryWithEpub library(display, input, widget, nullptr /*frontlight*/,
                              settings);
  library.run();

  saveBMP("test/golden/x3/test_library_with_epub.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_settings_view_x3_screenshot(void) {
  TestDisplay display(528, 792);
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();

  SettingsView view(display, input, widget, nullptr /*frontlight*/, settings);
  view.run();

  saveBMP("test/golden/x3/test_settings_view.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_fonts_x3_screenshot(void) {
  TestDisplay display(528, 792);
  display.clear();

  int y = 40;

  display.renderer.drawText(10, 20, y, "UI Normal 12: The quick brown fox");
  y += display.renderer.getLineHeight(10) + 8;

  display.renderer.drawText(11, 20, y, "UI Bold 12: jumps over the lazy dog");
  y += display.renderer.getLineHeight(11) + 8;

  display.renderer.drawText(
      20, 20, y, "UI Small 10: Sphynx of black quartz, judge my vow");
  y += display.renderer.getLineHeight(20) + 16;

  // Sans Medium
  display.renderer.drawText(50, 20, y,
                            "Sans M Regular: The quick brown fox jumps", true,
                            EpdFontFamily::REGULAR);
  y += display.renderer.getLineHeight(50) + 6;

  display.renderer.drawText(50, 20, y,
                            "Sans M Italic: The quick brown fox jumps", true,
                            EpdFontFamily::ITALIC);
  y += display.renderer.getLineHeight(50) + 6;

  display.renderer.drawText(50, 20, y, "Sans M Bold: The quick brown fox jumps",
                            true, EpdFontFamily::BOLD);
  y += display.renderer.getLineHeight(50) + 16;

  // Literata Serif Medium
  display.renderer.drawText(70, 20, y,
                            "Literata M Regular: The quick brown fox jumps",
                            true, EpdFontFamily::REGULAR);
  y += display.renderer.getLineHeight(70) + 6;

  display.renderer.drawText(70, 20, y,
                            "Literata M Italic: The quick brown fox jumps",
                            true, EpdFontFamily::ITALIC);
  y += display.renderer.getLineHeight(70) + 6;

  display.renderer.drawText(70, 20, y,
                            "Literata M Bold: The quick brown fox jumps", true,
                            EpdFontFamily::BOLD);
  y += display.renderer.getLineHeight(70) + 16;

  int maxW = display.getWidth() - 40;

  // Rich HTML & MD with Literata
  auto runs1 = InkRichTextParser::parse(
      "Literata HTML: <i>Italic</i>, <b>Bold</b>, <b><i>Both</i></b>!");
  auto blocks1 = display.renderer.wrapRichText(70, runs1, maxW, 10);
  for (const auto &b : blocks1) {
    display.renderer.drawRichText(70, 20, y, b);
    y += display.renderer.getLineHeight(70);
  }
  y += 6;

  auto runs2 =
      InkRichTextParser::parse("Literata MD: *Italic*, **Bold**, **_Both_**!");
  auto blocks2 = display.renderer.wrapRichText(70, runs2, maxW, 10);
  for (const auto &b : blocks2) {
    display.renderer.drawRichText(70, 20, y, b);
    y += display.renderer.getLineHeight(70);
  }
  y += 10;

  // Choice rich text (UI 12)
  auto runs3 =
      InkRichTextParser::parse("Choice UI: *Italic*, **Bold**, **_Both_**!");
  auto blocks3 = display.renderer.wrapRichText(10, runs3, maxW, 10);
  for (const auto &b : blocks3) {
    display.renderer.drawRichText(10, 20, y, b);
    y += display.renderer.getLineHeight(10);
  }

  saveBMP("test/golden/x3/test_fonts.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_external_fonts_x3_screenshot(void) {
  TestDisplay display(528, 792);
  display.clear();

  StreamingEpdFontFamily fam;
  const char *dirs[] = {"test/fonts", "sd_fonts", nullptr};
  TEST_ASSERT_TRUE(fam.load("orbitron", dirs));

  int y = 50;

  EpdFont r(fam.getData(EpdFontFamily::REGULAR));
  EpdFont b(fam.getData(EpdFontFamily::BOLD));
  EpdFont i(fam.getData(EpdFontFamily::ITALIC));
  EpdFont bi(fam.getData(EpdFontFamily::BOLD_ITALIC));
  EpdFontFamily sysFam(&r, &b, &i, &bi);

  display.renderer.insertFont(100, sysFam);
  display.renderer.removeStreamingFont(100);
  if (fam.hasStyle(EpdFontFamily::REGULAR))
    display.renderer.setStreamingFont(100, EpdFontFamily::REGULAR,
                                      fam.slot(EpdFontFamily::REGULAR));
  if (fam.hasStyle(EpdFontFamily::BOLD))
    display.renderer.setStreamingFont(100, EpdFontFamily::BOLD,
                                      fam.slot(EpdFontFamily::BOLD));
  if (fam.hasStyle(EpdFontFamily::ITALIC))
    display.renderer.setStreamingFont(100, EpdFontFamily::ITALIC,
                                      fam.slot(EpdFontFamily::ITALIC));
  if (fam.hasStyle(EpdFontFamily::BOLD_ITALIC))
    display.renderer.setStreamingFont(100, EpdFontFamily::BOLD_ITALIC,
                                      fam.slot(EpdFontFamily::BOLD_ITALIC));

  display.renderer.drawText(100, 20, y, "External Font (Orbitron):", true,
                            EpdFontFamily::REGULAR);
  y += display.renderer.getLineHeight(100) + 10;

  if (fam.hasStyle(EpdFontFamily::BOLD)) {
    display.renderer.drawText(100, 20, y, "Hello World from SD card!", true,
                              EpdFontFamily::BOLD);
  }

  saveBMP("test/golden/x3/test_external_fonts.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_modal_dialog_x3_screenshot(void) {
  TestDisplay display(528, 792);
  MockInput input;
  SystemUI ui(display);

  display.clear();
  display.renderer.drawText(10, 50, 100, "Background text...");

  ui.showConfirmDialog(input, "Confirm Action",
                       "Are you sure you want to exit the current story?");

  saveBMP("test/golden/x3/test_modal_dialog.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_modal_dialog_long_text_x3_screenshot(void) {
  TestDisplay display(528, 792);
  MockInput input;
  SystemUI ui(display);

  display.clear();
  display.renderer.drawText(10, 50, 100, "Background text...");

  ui.showConfirmDialog(
      input, nullptr,
      "Formatting the SD card will erase all saved story data, custom fonts, "
      "and user preferences. This action cannot be undone.");

  saveBMP("test/golden/x3/test_modal_dialog_long.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_loading_widget_x3_screenshot(void) {
  TestDisplay display(528, 792);
  SystemUI ui(display);

  ui.showLoading("Loading Story...", 0.65f);

  saveBMP("test/golden/x3/test_loading_widget.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_error_widget_x3_screenshot(void) {
  TestDisplay display(528, 792);
  SystemUI ui(display);

  ui.showMessage(
      "Failed to load story",
      "The story file is corrupted or could not be found.\nPlease try "
      "re-flashing the device or formatting the SD card.");

  saveBMP("test/golden/x3/test_error_widget.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_sleep_cover_x3_screenshot(void) {
  TestDisplay display(528, 792);
  SystemUI ui(display);

  ui.showSleepCover("Zzzzz...", "Sleep mode");

  saveBMP("test/golden/x3/test_sleep_cover.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_sleep_cover_image_x3_screenshot(void) {
  ensure_test_story_media();

  TestDisplay display(528, 792);
  SystemUI ui(display);

  BootManager::setStoryPath("test/story/story.bin");

  ui.showSleepCover("Zzzzz...", "Sleep mode");

  saveBMP("test/golden/x3/test_sleep_cover_image.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());

  TEST_ASSERT_EQUAL(1, 1);
}

void test_story_player_x3_screenshot(void) {
  TestDisplay display(528, 792);
  display.clear();

  int y = 50;
  display.renderer.drawText(50, 20, y, "You wake up in a dark room.", true,
                            EpdFontFamily::REGULAR);
  y += display.renderer.getLineHeight(50) + 10;
  display.renderer.drawText(50, 20, y, "The air is cold.", true,
                            EpdFontFamily::REGULAR);
  y += display.renderer.getLineHeight(50) + 20;

  display.renderer.drawText(50, 20, y, "What do you do?", true,
                            EpdFontFamily::BOLD);
  y += display.renderer.getLineHeight(50) + 30;

  int choiceFont = 10;
  int iconSize = 10;
  display.renderer.drawText(choiceFont, 40, y, "1. Look around", true);
  y += display.renderer.getLineHeight(choiceFont) + 10;
  display.renderer.fillRect(20, y - 2, display.getWidth() - 40,
                            display.renderer.getLineHeight(choiceFont) + 4,
                            true);
  display.renderer.drawTriangleIcon(
      24, y + (display.renderer.getLineHeight(choiceFont) - iconSize) / 2,
      iconSize, false);
  display.renderer.drawText(choiceFont, 40, y, "2. Go back to sleep", false);
  y += display.renderer.getLineHeight(choiceFont) + 10;
  display.renderer.drawText(choiceFont, 40, y, "3. Yell for help", true);

  FooterWidget footer;
  footer.btnBack = {true, "Menu", "Power"};
  footer.btnConfirm = {true, "Select", "Confirm"};
  footer.btnPrev = {true, "Up", "Prev"};
  footer.btnNext = {true, "Down", "Next"};
  footer.render(&display.renderer, display.getWidth(), display.getHeight());

  saveBMP("test/golden/x3/test_story_player.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_epub_page_x3_render(void) {
  TestDisplay display(528, 792);
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();

  BookEngine engine(display, input);
  engine.setBatteryWidget(&widget);
  engine.applySettings(settings);

  const char *epubPath = "test/the-strange-case-of-dr-jekyll-and-mr-hyde.epub";
  bool loaded = engine.loadBook(epubPath);
  TEST_ASSERT_TRUE_MESSAGE(loaded, "Failed to load test EPUB");

  // Call update to render the first page
  engine.update();

  saveBMP("test/golden/x3/test_epub_page_render.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_epub_page_2_x3_render(void) {
  TestDisplay display(528, 792);
  QueueMockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();

  BookEngine engine(display, input);
  engine.setBatteryWidget(&widget);
  engine.applySettings(settings);

  const char *epubPath = "test/the-strange-case-of-dr-jekyll-and-mr-hyde.epub";
  bool loaded = engine.loadBook(epubPath);
  TEST_ASSERT_TRUE_MESSAGE(loaded, "Failed to load test EPUB");

  // First page render (cover)
  engine.update();

  // Advance to page 2 (text page)
  input.push(ButtonEvent::DOWN);
  engine.update();

  saveBMP("test/golden/x3/test_epub_page_2_render.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_epub_exit_modal_x3_render(void) {
  TestDisplay display(528, 792);
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();

  BookEngine engine(display, input);
  engine.setBatteryWidget(&widget);
  engine.applySettings(settings);

  const char *epubPath = "test/the-strange-case-of-dr-jekyll-and-mr-hyde.epub";
  bool loaded = engine.loadBook(epubPath);
  TEST_ASSERT_TRUE_MESSAGE(loaded, "Failed to load test EPUB");

  // First page render (cover)
  engine.update();

  // Show exit modal with progress percentage and battery widget
  char progressStr[32];
  snprintf(progressStr, sizeof(progressStr), "%d%%",
           engine.getProgressPercentage());
  ModalDialogWidget::show(display, input, &widget, "Exit Reader",
                          "Do you want to exit to the menu?", progressStr);

  saveBMP("test/golden/x3/test_epub_exit_modal.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_epub_toc_modal_x3_render(void) {
  TestDisplay display(528, 792);
  QueueMockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();
  settings.touchChoicesEnabled = false; // X3 non-touch: 10 items per page

  BookEngine engine(display, input);
  engine.setBatteryWidget(&widget);
  engine.applySettings(settings);

  const char *epubPath = "test/the-strange-case-of-dr-jekyll-and-mr-hyde.epub";
  bool loaded = engine.loadBook(epubPath);
  TEST_ASSERT_TRUE_MESSAGE(loaded, "Failed to load test EPUB");

  // First page render (cover)
  engine.update();

  // Advance to page 2 (chapter text: Story of the Door)
  input.push(ButtonEvent::DOWN);
  engine.update();

  // Queue QUIT so the TOC modal exits after rendering
  input.push(ButtonEvent::QUIT);
  engine.showTableOfContents();

  saveBMP("test/golden/x3/test_epub_toc_modal.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_choice_states_x3_screenshot(void) {
  TestDisplay display(528, 792);
  display.clear();

  int marginX = 24;
  int width = display.getWidth();
  int narrativeWidth = width - (2 * marginX);
  int indicatorWidth = 24;

  int y = 45;
  int narrativeFont = 50; // Sans Medium

  auto narrativeRuns = InkRichTextParser::parse(
      "You stand at the threshold of the forgotten vault. A cold whisper "
      "echoes from the darkness below, asking what path you will choose.");
  auto narrativeBlocks = display.renderer.wrapRichText(
      narrativeFont, narrativeRuns, narrativeWidth, 10);
  for (const auto &b : narrativeBlocks) {
    display.renderer.drawRichText(narrativeFont, marginX, y, b);
    y += display.renderer.getLineHeight(narrativeFont);
  }
  y += 15;

  display.renderer.fillRect(marginX, y, narrativeWidth, 2, true);
  y += 20;

  int choiceFont = 10; // UI 12
  int choiceLineHeight = display.renderer.getLineHeight(choiceFont);
  int choicePadding = choiceLineHeight / 3;
  int choiceContentWidth = narrativeWidth - indicatorWidth;

  auto drawChoiceItem = [&](const char *text, bool focused) {
    auto runs = InkRichTextParser::parse(text);
    auto blocks =
        display.renderer.wrapRichText(choiceFont, runs, choiceContentWidth, 10);
    int numLines = std::max((size_t)1, blocks.size());
    int textHeight = numLines * choiceLineHeight;
    int blockHeight = textHeight + 8;
    int verticalOffset = 4;

    if (focused) {
      display.renderer.fillRect(marginX - 4, y, narrativeWidth + 8, blockHeight,
                                true);
    }

    bool textBlack = !focused;
    int iconSize = 10;
    int iconX = marginX + 4;
    int textY = y + verticalOffset;
    for (size_t i = 0; i < blocks.size(); ++i) {
      if (i == 0 && focused) {
        display.renderer.drawTriangleIcon(
            iconX, textY + (choiceLineHeight - iconSize) / 2, iconSize,
            textBlack);
      }
      display.renderer.drawRichText(choiceFont, marginX + indicatorWidth, textY,
                                    blocks[i], textBlack);
      textY += choiceLineHeight;
    }
    y += blockHeight + choicePadding;
  };

  drawChoiceItem("Examine the runes on the archway", false);
  drawChoiceItem("Step forward with your **drawn blade**", false);
  drawChoiceItem("Turn back and <i>seal the heavy gate</i>", true);
  drawChoiceItem("Search the stone walls for hidden mechanisms", false);

  FooterWidget footer;
  footer.btnBack = {true, "Menu", "Back"};
  footer.btnConfirm = {true, "Select", "Confirm"};
  footer.btnPrev = {true, "Up", "Prev"};
  footer.btnNext = {true, "Down", "Next"};
  footer.render(&display.renderer, display.getWidth(), display.getHeight());

  saveBMP("test/golden/x3/test_choices.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_choice_states_touch_x3_screenshot(void) {
  TestDisplay display(528, 792);
  display.clear();

  int marginX = 24;
  int width = display.getWidth();
  int narrativeWidth = width - (2 * marginX);
  int indicatorWidth = 24;

  int y = 45;
  int narrativeFont = 50; // Sans Medium

  auto narrativeRuns = InkRichTextParser::parse(
      "You stand at the threshold of the forgotten vault. A cold whisper "
      "echoes from the darkness below, asking what path you will choose.");
  auto narrativeBlocks = display.renderer.wrapRichText(
      narrativeFont, narrativeRuns, narrativeWidth, 10);
  for (const auto &b : narrativeBlocks) {
    display.renderer.drawRichText(narrativeFont, marginX, y, b);
    y += display.renderer.getLineHeight(narrativeFont);
  }
  y += 15;

  display.renderer.fillRect(marginX, y, narrativeWidth, 2, true);
  y += 20;

  int choiceFont = 10; // UI 12
  int choiceLineHeight = display.renderer.getLineHeight(choiceFont);
  int choicePadding = choiceLineHeight / 3;
  int choiceContentWidth = narrativeWidth - indicatorWidth;

  auto drawChoiceItem = [&](const char *text, bool focused) {
    auto runs = InkRichTextParser::parse(text);
    auto blocks =
        display.renderer.wrapRichText(choiceFont, runs, choiceContentWidth, 10);
    int numLines = std::max((size_t)1, blocks.size());
    int textHeight = numLines * choiceLineHeight;
    int blockHeight = std::max(64, textHeight);
    int verticalOffset = (blockHeight - textHeight) / 2;

    if (focused) {
      display.renderer.fillRect(marginX - 4, y, narrativeWidth + 8, blockHeight,
                                true);
    }

    bool textBlack = !focused;
    int iconSize = 10;
    int iconX = marginX + 4;
    int textY = y + verticalOffset;
    for (size_t i = 0; i < blocks.size(); ++i) {
      if (i == 0 && focused) {
        display.renderer.drawTriangleIcon(
            iconX, textY + (choiceLineHeight - iconSize) / 2, iconSize,
            textBlack);
      }
      display.renderer.drawRichText(choiceFont, marginX + indicatorWidth, textY,
                                    blocks[i], textBlack);
      textY += choiceLineHeight;
    }
    y += blockHeight + choicePadding;
  };

  drawChoiceItem("Examine the runes on the archway", true);
  drawChoiceItem("Step forward with your **drawn blade**", false);
  drawChoiceItem("Turn back and <i>seal the heavy gate</i>", false);

  FooterWidget footer;
  footer.btnBack = {true, "Menu", "Back"};
  footer.btnConfirm = {true, "Select", "Confirm"};
  footer.btnPrev = {true, "Up", "Prev"};
  footer.btnNext = {true, "Down", "Next"};
  footer.render(&display.renderer, display.getWidth(), display.getHeight());

  saveBMP("test/golden/x3/test_choices_touch.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_quick_menu_x3_screenshot(void) {
  TestDisplay display(528, 792);
  MockInput input;
  AppSettings settings = AppSettings::defaults();
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  QuickMenuWidget ui(display, input, widget, nullptr /*frontlight*/, settings);

  display.clear();
  display.renderer.drawText(10, 50, 600, "Background text...", true);

  ui.show();

  saveBMP("test/golden/x3/test_quick_menu.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());

  TEST_ASSERT_EQUAL(1, 1);
}

void test_quick_menu_disabled_choices_x3_screenshot(void) {
  TestDisplay display(528, 792);
  MockInput input;
  AppSettings settings = AppSettings::defaults();
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  QuickMenuWidget ui(display, input, widget, nullptr /*frontlight*/, settings,
                     /*choicesEnabled=*/false);

  display.clear();
  display.renderer.drawText(10, 50, 600, "Background text...", true);

  ui.show();

  saveBMP("test/golden/x3/test_quick_menu_book_mode.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());

  TEST_ASSERT_EQUAL(1, 1);
}

void test_image_widget_x3_screenshot(void) {
  ensure_test_story_media();

  TestDisplay display(528, 792);
  MockInput input;
  SDLStorage storage;
  InkEngine engine(display, input, storage);

  BootManager::setStoryPath("test/story/story.bin");
  engine.loadStory("test/story/story.bin");
  engine.update();

  saveBMP("test/golden/x3/test_image_widget.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());

  TEST_ASSERT_EQUAL(1, 1);
}

void test_story_menu_full_x3_screenshot(void) {
  TestDisplay display(528, 792);
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);

  display.clear();
  display.renderer.drawText(10, 50, 100, "Background text...");

  std::vector<std::string> items = {"Save and exit",
                                    "Rewind to last checkpoint", "Rewind to...",
                                    "Restart story"};

  MenuModalWidget::show(display, input, &widget, "Story Menu", items, 2);

  saveBMP("test/golden/x3/test_story_menu_full.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_story_menu_no_checkpoints_x3_screenshot(void) {
  TestDisplay display(528, 792);
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);

  display.clear();
  display.renderer.drawText(10, 50, 100, "Background text...");

  std::vector<std::string> items = {"Save and exit", "Restart story"};

  MenuModalWidget::show(display, input, &widget, "Story Menu", items, 0);

  saveBMP("test/golden/x3/test_story_menu_no_checkpoints.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_rewind_to_submenu_x3_screenshot(void) {
  TestDisplay display(528, 792);
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);

  display.clear();
  display.renderer.drawText(10, 50, 100, "Background text...");

  std::vector<std::string> items = {
      "The Plan", "The Heist", "The Twist",
      "The Second Twist Where It Turns Out It Was All Part Of The Plan In The "
      "First Place"};

  MenuModalWidget::show(display, input, &widget, "Rewind to...", items, 3);

  saveBMP("test/golden/x3/test_rewind_to_submenu.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_confirm_restart_modal_x3_screenshot(void) {
  TestDisplay display(528, 792);
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);

  display.clear();
  display.renderer.drawText(10, 50, 100, "Background text...");

  ModalDialogWidget::show(
      display, input, &widget, "Confirm Restart",
      "Are you sure you\nwant to restart ?\nProgress will be lost");

  saveBMP("test/golden/x3/test_confirm_restart_modal.bmp",
          display.eink.getFrameBuffer(), display.getWidth(),
          display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

void test_runtime_error_modal_and_recovery(void) {
  TestDisplay display;
  MockInput input;
  SDLStorage storage;
  InkEngine engine(display, input, storage);

  // Setup initial checkpoint so rewind path is exercised
  uint8_t dummySnap[] = {0x01, 0x02, 0x03};
  std::deque<WrappedLine> hist;
  WrappedLine wl;
  wl.block = TextBlock("Initial scene text.");
  hist.push_back(wl);
  engine.getSaveManager().saveCheckpoint("Chapter 1", dummySnap, sizeof(dummySnap), hist);

  TEST_ASSERT_TRUE(engine.getSaveManager().hasNamedCheckpoints());

  // Trigger error handler with mock assert
  // MockInput returns QUIT on poll, so confirm dialog will decline rewind and exit cleanly
  engine.handleRuntimeError("Synthetic assertion: invalid bytecode operation");

  // Since user cancelled/quit the confirm dialog, state should transition to DONE
  TEST_ASSERT_EQUAL(InkEngine::State::DONE, engine.getState());
  TEST_ASSERT_FALSE(engine.shouldSleep());
}

#include "fwupdate/OtaSlotDesc.h"

void test_ota_slot_desc_parse_and_cache_match(void) {
  auto makeImage = [](const char *proj, const char *ver, uint8_t shaSeed) {
    std::vector<uint8_t> buf(ota_slot::kProbeBytes, 0);
    buf[0] = ota_slot::kImageMagic;
    uint8_t *desc = buf.data() + ota_slot::kAppDescOffset;
    desc[0] = 0x32;
    desc[1] = 0x54;
    desc[2] = 0xCD;
    desc[3] = 0xAB;
    if (ver) strncpy(reinterpret_cast<char *>(desc + ota_slot::kVersionOffset), ver, 31);
    if (proj) strncpy(reinterpret_cast<char *>(desc + ota_slot::kProjectNameOffset), proj, 31);
    for (size_t i = 0; i < 32; ++i) {
      desc[ota_slot::kElfSha256Offset + i] = static_cast<uint8_t>(shaSeed + i);
    }
    return buf;
  };

  // Valid ESP-IDF app with meaningful project_name
  auto microslate = makeImage("MicroSlate", "v1.2.0", 0x10);
  ota_slot::OtaSlotInfo info1;
  TEST_ASSERT_TRUE(ota_slot::parseOtaImageHeader(microslate.data(), microslate.size(), info1));
  TEST_ASSERT_TRUE(info1.valid);
  TEST_ASSERT_TRUE(info1.hasMeaningfulName());
  TEST_ASSERT_EQUAL_STRING("MicroSlate", info1.projectName);
  TEST_ASSERT_EQUAL_STRING("v1.2.0", info1.version);

  // Valid Arduino-ESP32 app (generic project_name -> not meaningful, but valid + SHA matches)
  auto arduino1 = makeImage("arduino-lib-builder", "ee57070", 0x42);
  auto arduino2 = makeImage("arduino-lib-builder", "ee57070", 0x42);
  auto arduinoDiff = makeImage("arduino-lib-builder", "ee57070", 0x99);
  ota_slot::OtaSlotInfo a1, a2, aDiff;
  TEST_ASSERT_TRUE(ota_slot::parseOtaImageHeader(arduino1.data(), arduino1.size(), a1));
  TEST_ASSERT_TRUE(ota_slot::parseOtaImageHeader(arduino2.data(), arduino2.size(), a2));
  TEST_ASSERT_TRUE(ota_slot::parseOtaImageHeader(arduinoDiff.data(), arduinoDiff.size(), aDiff));
  TEST_ASSERT_FALSE(a1.hasMeaningfulName());
  TEST_ASSERT_TRUE(a1.matchesElfSha256(a2));
  TEST_ASSERT_FALSE(a1.matchesElfSha256(aDiff));
  TEST_ASSERT_FALSE(a1.matchesElfSha256(info1));

  // Reject Ink story .bin ("eenk" header), erased 0xFF flash, all-zero SHA, and short buffers
  ota_slot::OtaSlotInfo bad;
  std::vector<uint8_t> erased(ota_slot::kProbeBytes, 0xFF);
  TEST_ASSERT_FALSE(ota_slot::parseOtaImageHeader(erased.data(), erased.size(), bad));
  TEST_ASSERT_FALSE(bad.valid);

  auto badMagic = microslate;
  badMagic[0] = 'e';
  TEST_ASSERT_FALSE(ota_slot::parseOtaImageHeader(badMagic.data(), badMagic.size(), bad));

  auto badDesc = microslate;
  badDesc[ota_slot::kAppDescOffset] = 0x00;
  TEST_ASSERT_FALSE(ota_slot::parseOtaImageHeader(badDesc.data(), badDesc.size(), bad));

  auto zeroSha = microslate;
  memset(zeroSha.data() + ota_slot::kAppDescOffset + ota_slot::kElfSha256Offset, 0x00, 32);
  TEST_ASSERT_FALSE(ota_slot::parseOtaImageHeader(zeroSha.data(), zeroSha.size(), bad));

  TEST_ASSERT_FALSE(ota_slot::parseOtaImageHeader(microslate.data(), ota_slot::kProbeBytes - 1, bad));

  // Streaming fallback scanner: CrossPoint vs CrossPlay precedence, including split chunks
  {
    ota_slot::KnownAppScanner s;
    const char *part1 = "blah CrossPoi";
    const char *part2 = "nt-ESP32-2.0.0 tail";
    s.feed(reinterpret_cast<const uint8_t *>(part1), strlen(part1));
    TEST_ASSERT_NULL(s.detectedName());
    s.feed(reinterpret_cast<const uint8_t *>(part2), strlen(part2));
    TEST_ASSERT_NOT_NULL(s.detectedName());
    TEST_ASSERT_EQUAL_STRING("CrossPoint", s.detectedName());
  }
  {
    ota_slot::KnownAppScanner s;
    const char *chunk1 = "CrossPoint-ESP32-2.0.0 ... CrossPlay-";
    const char *chunk2 = "ESP32-1.16.1";
    s.feed(reinterpret_cast<const uint8_t *>(chunk1), strlen(chunk1));
    TEST_ASSERT_EQUAL_STRING("CrossPoint", s.detectedName());
    s.feed(reinterpret_cast<const uint8_t *>(chunk2), strlen(chunk2));
    TEST_ASSERT_EQUAL_STRING("CrossPlay", s.detectedName());
  }
  {
    ota_slot::KnownAppScanner s;
    const char *unrelated = "random firmware bytes";
    s.feed(reinterpret_cast<const uint8_t *>(unrelated), strlen(unrelated));
    TEST_ASSERT_NULL(s.detectedName());
  }
}

void test_ota_slot_verify_image_stream() {
  // Minimal FIPS 180-4 SHA-256 for host-side verification of verifyImageStream()
  struct TestSha256 {
    uint32_t h[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                     0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
    uint8_t block[64] = {};
    size_t blockLen = 0;
    uint64_t totalBytes = 0;

    static uint32_t rotr(uint32_t x, uint32_t n) { return (x >> n) | (x << (32 - n)); }

    void compress(const uint8_t b[64]) {
      static constexpr uint32_t k[64] = {
          0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
          0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
          0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
          0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
          0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
          0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
          0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
          0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};
      uint32_t w[64];
      for (int i = 0; i < 16; ++i) {
        w[i] = (uint32_t(b[i * 4]) << 24) | (uint32_t(b[i * 4 + 1]) << 16) |
               (uint32_t(b[i * 4 + 2]) << 8) | uint32_t(b[i * 4 + 3]);
      }
      for (int i = 16; i < 64; ++i) {
        uint32_t s0 = rotr(w[i - 15], 7) ^ rotr(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr(w[i - 2], 17) ^ rotr(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
      }
      uint32_t a = h[0], bb = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
      for (int i = 0; i < 64; ++i) {
        uint32_t S1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = hh + S1 + ch + k[i] + w[i];
        uint32_t S0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
        uint32_t maj = (a & bb) ^ (a & c) ^ (bb & c);
        uint32_t t2 = S0 + maj;
        hh = g; g = f; f = e; e = d + t1;
        d = c; c = bb; bb = a; a = t1 + t2;
      }
      h[0] += a; h[1] += bb; h[2] += c; h[3] += d;
      h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }

    void update(const uint8_t *data, size_t len) {
      totalBytes += len;
      size_t off = 0;
      if (blockLen > 0) {
        size_t take = std::min(64 - blockLen, len);
        memcpy(block + blockLen, data, take);
        blockLen += take;
        off += take;
        if (blockLen == 64) {
          compress(block);
          blockLen = 0;
        }
      }
      while (len - off >= 64) {
        compress(data + off);
        off += 64;
      }
      if (off < len) {
        blockLen = len - off;
        memcpy(block, data + off, blockLen);
      }
    }

    void finish(uint8_t out[32]) {
      uint64_t bits = totalBytes * 8;
      uint8_t pad = 0x80;
      update(&pad, 1);
      uint8_t zero = 0x00;
      while (blockLen != 56) update(&zero, 1);
      uint8_t lenBe[8];
      for (int i = 0; i < 8; ++i) lenBe[i] = static_cast<uint8_t>(bits >> (56 - i * 8));
      update(lenBe, 8);
      for (int i = 0; i < 8; ++i) {
        out[i * 4] = static_cast<uint8_t>(h[i] >> 24);
        out[i * 4 + 1] = static_cast<uint8_t>(h[i] >> 16);
        out[i * 4 + 2] = static_cast<uint8_t>(h[i] >> 8);
        out[i * 4 + 3] = static_cast<uint8_t>(h[i]);
      }
    }
  };

  struct MemCtx {
    const std::vector<uint8_t> *buf;
    TestSha256 sha;
  };

  auto runVerify = [](const std::vector<uint8_t> &img, uint16_t chipId, size_t scratchCap = 64) {
    MemCtx ctx{&img, TestSha256{}};
    ota_slot::VerifyOps ops;
    ops.ctx = &ctx;
    ops.read = [](void *c, size_t off, uint8_t *dst, size_t len) -> bool {
      auto *m = static_cast<MemCtx *>(c);
      if (off > m->buf->size() || len > m->buf->size() - off) return false;
      memcpy(dst, m->buf->data() + off, len);
      return true;
    };
    ops.shaUpdate = [](void *c, const uint8_t *d, size_t l) {
      static_cast<MemCtx *>(c)->sha.update(d, l);
    };
    ops.shaFinish = [](void *c, uint8_t out[32]) {
      static_cast<MemCtx *>(c)->sha.finish(out);
    };
    std::vector<uint8_t> scratch(scratchCap);
    return ota_slot::verifyImageStream(img.size(), chipId, scratch.data(), scratch.size(), ops);
  };

  // Build a valid synthetic 2-segment ESP32 image inside a larger 0xFF-filled partition
  auto makeSyntheticImage = [](uint16_t chipId, bool hashAppended) {
    std::vector<uint8_t> img(24, 0);
    img[0] = 0xE9;
    img[1] = 2;  // 2 segments
    img[12] = static_cast<uint8_t>(chipId & 0xFF);
    img[13] = static_cast<uint8_t>(chipId >> 8);
    img[23] = hashAppended ? 1 : 0;

    uint8_t xorAcc = ota_slot::kChecksumSeed;
    auto appendSeg = [&](size_t len, uint8_t seed) {
      uint8_t hdr[8] = {0, 0, 0, 0,
                        static_cast<uint8_t>(len & 0xFF),
                        static_cast<uint8_t>((len >> 8) & 0xFF),
                        static_cast<uint8_t>((len >> 16) & 0xFF),
                        static_cast<uint8_t>((len >> 24) & 0xFF)};
      img.insert(img.end(), hdr, hdr + 8);
      for (size_t i = 0; i < len; ++i) {
        uint8_t b = static_cast<uint8_t>((seed + i * 37) & 0xFF);
        img.push_back(b);
        xorAcc ^= b;
      }
    };
    appendSeg(300, 0x11);
    appendSeg(173, 0x77);

    const size_t padEnd = (img.size() + 16u) & ~static_cast<size_t>(15u);
    img.resize(padEnd, 0);
    img[padEnd - 1] = xorAcc;

    if (hashAppended) {
      TestSha256 sha;
      sha.update(img.data(), img.size());
      uint8_t digest[32];
      sha.finish(digest);
      img.insert(img.end(), digest, digest + 32);
    }

    // Pad with trailing 0xFF flash bytes to simulate a real OTA partition
    img.resize(4096, 0xFF);
    return img;
  };

  // 1. Valid image with SHA-256 trailer
  const std::vector<uint8_t> good = makeSyntheticImage(0x0009, true);
  TEST_ASSERT_EQUAL(ota_slot::VerifyResult::OK, runVerify(good, 0x0009));

  // 2. Wrong chip_id rejected
  TEST_ASSERT_EQUAL(ota_slot::VerifyResult::BAD_CHIP, runVerify(good, 0x0005));

  // 3. Bad magic rejected
  {
    auto bad = good;
    bad[0] = 0x00;
    TEST_ASSERT_EQUAL(ota_slot::VerifyResult::BAD_MAGIC, runVerify(bad, 0x0009));
  }

  // 4. Aborted OTA write (valid header + 0xFF-erased tail) rejected!
  {
    auto aborted = good;
    std::fill(aborted.begin() + 350, aborted.end(), 0xFF);
    const auto r = runVerify(aborted, 0x0009);
    TEST_ASSERT_TRUE(r == ota_slot::VerifyResult::BAD_CHECKSUM ||
                     r == ota_slot::VerifyResult::BAD_SHA);
  }

  // 5. Two-byte bit-flip that preserves XOR checksum still caught by SHA-256!
  {
    auto xorSneaky = good;
    xorSneaky[40] ^= 0x01;
    xorSneaky[41] ^= 0x01;  // cancels out XOR checksum!
    TEST_ASSERT_EQUAL(ota_slot::VerifyResult::BAD_SHA, runVerify(xorSneaky, 0x0009));
  }

  // 6. Corrupted SHA trailer caught
  {
    auto badSha = good;
    // padEnd = (24 + 8+300 + 8+173 + 16) & ~15 = (513 + 16) & ~15 = 528
    badSha[528 + 10] ^= 0x80;
    TEST_ASSERT_EQUAL(ota_slot::VerifyResult::BAD_SHA, runVerify(badSha, 0x0009));
  }

  // 7. Segment length overflow (0xFFFFFFFF) caught safely without UB
  {
    auto overflow = good;
    overflow[28] = 0xFF;
    overflow[29] = 0xFF;
    overflow[30] = 0xFF;
    overflow[31] = 0xFF;
    TEST_ASSERT_EQUAL(ota_slot::VerifyResult::BAD_SEGMENTS, runVerify(overflow, 0x0009));
  }

  // 8. XOR-only image (hashAppended == 0)
  {
    auto xorOnly = makeSyntheticImage(0x0005, false);
    TEST_ASSERT_EQUAL(ota_slot::VerifyResult::OK, runVerify(xorOnly, 0x0005));
    xorOnly[40] ^= 0x01;
    TEST_ASSERT_EQUAL(ota_slot::VerifyResult::BAD_CHECKSUM, runVerify(xorOnly, 0x0005));
  }

  // 9. If a real compiled ESP32 firmware.bin is present, verify it end-to-end too
  FILE *fp = fopen(".pio/build/x4pro/firmware.bin", "rb");
  if (fp) {
    fseek(fp, 0, SEEK_END);
    long sz = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (sz > 0) {
      std::vector<uint8_t> realFw(static_cast<size_t>(sz));
      TEST_ASSERT_EQUAL(static_cast<size_t>(sz), fread(realFw.data(), 1, realFw.size(), fp));
      // 0x0009 = ESP32-S3 chip_id
      TEST_ASSERT_EQUAL(ota_slot::VerifyResult::OK, runVerify(realFw, 0x0009, 4096));
      realFw[realFw.size() / 2] ^= 0x01;
      TEST_ASSERT_NOT_EQUAL(ota_slot::VerifyResult::OK, runVerify(realFw, 0x0009, 4096));
    }
    fclose(fp);
  }
}

#endif

void test_i18n_helpers(void) {
  // UTF-8 aware uppercase: ASCII + Latin-1 + oe ligature, byte length preserved.
  std::string s = "réglages à l'œuvre: ça déçoit ÿ ß ÷";
  const size_t len = s.size();
  I18n::toUpper(s);
  TEST_ASSERT_EQUAL_STRING("RÉGLAGES À L'ŒUVRE: ÇA DÉÇOIT ÿ ß ÷", s.c_str());
  TEST_ASSERT_EQUAL(len, s.size());

  std::string empty;
  I18n::toUpper(empty); // must not touch &s[0] of an empty string
  TEST_ASSERT_TRUE(empty.empty());

  char buf[16] = "préc.";
  I18n::toUpper(buf);
  TEST_ASSERT_EQUAL_STRING("PRÉC.", buf);

  // Truncated multi-byte sequence must not read past the terminator.
  char trunc[4] = {'a', (char)0xC3, 0, 'z'};
  utf8ToUpperInPlace(trunc);
  TEST_ASSERT_EQUAL_STRING("A\xC3", trunc);

  // format() grows past its stack buffer.
  std::string longArg(300, 'x');
  std::string f = I18n::format("[%s] %u", longArg.c_str(), 7u);
  TEST_ASSERT_EQUAL(longArg.size() + 4, f.size());
  TEST_ASSERT_EQUAL_STRING("] 7", f.c_str() + f.size() - 3);
}

// ── Library: delete an entry (long press on OPEN) ───────────────────────────

static void testMkdir(const char *dir) {
#ifdef _WIN32
  _mkdir(dir);
#else
  mkdir(dir, 0755);
#endif
}

static void testTouch(const char *path) {
  FILE *f = fopen(path, "wb");
  TEST_ASSERT_NOT_NULL_MESSAGE(f, path);
  fputs("x", f);
  fclose(f);
}

static bool testExists(const char *path) {
  struct stat st;
  return stat(path, &st) == 0;
}

void test_content_files_remove(void) {
  testMkdir("test_tmp_delete");
  testMkdir("test_tmp_delete/eenkdel_story");
  testMkdir(".eenk_saves");
  testMkdir(".eenk_cache");

  // Ink story in its own folder: .bin + .media sidecar + save.
  const char *story = "test_tmp_delete/eenkdel_story/main.bin";
  auto sd = ContentFiles::derivedPaths(story, false);
  TEST_ASSERT_EQUAL_STRING("test_tmp_delete/eenkdel_story/main.media", sd.media);
  TEST_ASSERT_EQUAL_STRING(".eenk_saves/eenkdel_story.sav", sd.save);
  TEST_ASSERT_EQUAL_STRING("", sd.cacheDir);
  testTouch(story);
  testTouch(sd.media);
  testTouch(sd.save);
  testTouch("test_tmp_delete/eenkdel_story/font.epdfont"); // never touched

  // A save another entry still uses is kept.
  TEST_ASSERT_TRUE(ContentFiles::removeEntry(
      story, false, [&](const char *p) { return strcmp(p, sd.save) == 0; }));
  TEST_ASSERT_FALSE(testExists(story));
  TEST_ASSERT_FALSE(testExists(sd.media));
  TEST_ASSERT_TRUE(testExists(sd.save));
  TEST_ASSERT_TRUE(testExists("test_tmp_delete/eenkdel_story/font.epdfont"));
  remove(sd.save);

  // EPUB: .epub + save + cache folder (with a nested folder).
  const char *book = "test_tmp_delete/eenkdel_book.epub";
  auto bd = ContentFiles::derivedPaths(book, true);
  TEST_ASSERT_EQUAL_STRING(".eenk_saves/eenkdel_book.sav", bd.save);
  TEST_ASSERT_EQUAL_STRING(".eenk_cache/eenkdel_book", bd.cacheDir);
  testTouch(book);
  testTouch(bd.save);
  testMkdir(bd.cacheDir);
  testMkdir(".eenk_cache/eenkdel_book/sub");
  testTouch(".eenk_cache/eenkdel_book/thumb.bin");
  testTouch(".eenk_cache/eenkdel_book/sub/fb_0_0_0.bin");
  TEST_ASSERT_TRUE(ContentFiles::removeEntry(book, true));
  TEST_ASSERT_FALSE(testExists(book));
  TEST_ASSERT_FALSE(testExists(bd.save));
  TEST_ASSERT_FALSE(testExists(bd.cacheDir));

  remove("test_tmp_delete/eenkdel_story/font.epdfont");
  rmdir("test_tmp_delete/eenkdel_story");
  rmdir("test_tmp_delete");
}

// Library over real files in test_tmp_delete/, exposing the delete flow.
class DeleteTestLibrary : public Library {
public:
  using Library::Library;
  int count() const { return _numEntries; }
  int selected() const { return _selectedIndex; }
  void select(int i) { _selectedIndex = i; }
  const char *pathAt(int i) const { return _entries[i].path; }
  void promptDelete(int i) { promptDeleteEntry(i); }
  bool longPress() { return isLongConfirmPress(); }
  void scan() { scanSD(); }

protected:
  void scanSD() override {
    clearEntries();
    _numEntries = 0;
    const char *files[] = {"test_tmp_delete/a.bin", "test_tmp_delete/b.bin",
                           "test_tmp_delete/c.epub"};
    for (const char *p : files) {
      if (!testExists(p))
        continue;
      StoryEntry &e = _entries[_numEntries++];
      snprintf(e.path, sizeof(e.path), "%s", p);
      titleFromPath(p, e.title, sizeof(e.title));
      e.contentType = strstr(p, ".epub") ? StoryEntry::ContentType::EPUB_BOOK
                                         : StoryEntry::ContentType::INK_STORY;
      e.sizeBytes = 1;
    }
    finishScan();
  }
};

// CONFIRM reported held for a while, then released.
class HeldConfirmInput : public QueueMockInput {
public:
  uint32_t releaseAfterMs = 0;
  uint32_t start = 0;
  bool isConfirmHeld() override {
    if (start == 0)
      start = millis();
    return millis() - start < releaseAfterMs;
  }
};

void test_library_delete_entry(void) {
  testMkdir("test_tmp_delete");
  testTouch("test_tmp_delete/a.bin");
  testTouch("test_tmp_delete/b.bin");
  testTouch("test_tmp_delete/c.epub");

  TestDisplay display;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();

  // Short press opens, a 2 s hold is a long press.
  {
    HeldConfirmInput input;
    DeleteTestLibrary lib(display, input, widget, nullptr, settings);
    input.releaseAfterMs = 100;
    TEST_ASSERT_FALSE(lib.longPress());
    input.start = 0;
    input.releaseAfterMs = 5000;
    const uint32_t t0 = millis();
    TEST_ASSERT_TRUE(lib.longPress());
    TEST_ASSERT_TRUE(millis() - t0 >= 2000);
    TEST_ASSERT_TRUE(millis() - t0 < 4000); // does not wait for the release
  }

  // Cancel keeps the file.
  {
    QueueMockInput input;
    input.push(ButtonEvent::BACK);
    DeleteTestLibrary lib(display, input, widget, nullptr, settings);
    lib.scan();
    TEST_ASSERT_EQUAL(3, lib.count());
    lib.promptDelete(1);
    TEST_ASSERT_TRUE(testExists("test_tmp_delete/b.bin"));
    TEST_ASSERT_EQUAL(3, lib.count());
  }

  // Confirm deletes, the list is rescanned and the selection stays in place.
  {
    QueueMockInput input;
    input.push(ButtonEvent::CONFIRM);
    DeleteTestLibrary lib(display, input, widget, nullptr, settings);
    lib.scan();
    lib.select(2);
    lib.promptDelete(2);
    TEST_ASSERT_FALSE(testExists("test_tmp_delete/c.epub"));
    TEST_ASSERT_EQUAL(2, lib.count());
    TEST_ASSERT_EQUAL(1, lib.selected());
    TEST_ASSERT_EQUAL_STRING("test_tmp_delete/b.bin", lib.pathAt(1));
  }

  remove("test_tmp_delete/a.bin");
  remove("test_tmp_delete/b.bin");
  rmdir("test_tmp_delete");
}

void test_library_delete_dialog_screenshot(void) {
  TestDisplay display;
  MockInput input; // QUIT: the dialog renders once and cancels
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();

  TestLibrary lib(display, input, widget, nullptr, settings);
  lib.run(); // renders the list, then QUIT returns
  ModalDialogWidget::show(
      display, input, &widget, I18n::tr(StrId::LIB_DELETE_TITLE),
      I18n::format(I18n::tr(StrId::LIB_DELETE_MSG_FMT), "The Hitchhiker's Guide")
          .c_str());

  saveBMP("test/golden/test_library_delete_dialog.bmp",
          display.eink.getFrameBuffer(), display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

// printf conversions of a format string, e.g. "%u.%u MB" -> {"%u", "%u"}.
static std::vector<std::string> printfConversions(const char *s) {
  std::vector<std::string> out;
  for (const char *p = s; *p; ++p) {
    if (*p != '%')
      continue;
    const char *start = p++;
    while (*p && strchr("-+ #0123456789.lhjztL", *p))
      ++p;
    if (!*p)
      break;
    out.emplace_back(start, static_cast<size_t>(p - start + 1));
  }
  return out;
}

void test_i18n_tables(void) {
  const size_t count = static_cast<size_t>(StrId::COUNT);
  for (size_t l = 0; l < I18n::kLanguageCount; ++l) {
    const auto lang = static_cast<I18n::Language>(l);
    size_t missing = 0;
    for (size_t i = 0; i < count; ++i) {
      const auto id = static_cast<StrId>(i);
      const char *en = I18n::translation(I18n::Language::EN, id);
      TEST_ASSERT_NOT_NULL_MESSAGE(en, I18n::keyName(id)); // fallback is complete
      const char *text = I18n::translation(lang, id);
      if (!text) {
        ++missing;
        continue;
      }
      // Runtime lookup loses -Wformat checking: every translation must use the
      // exact same printf conversions as English (any key, not only *_FMT).
      std::string msg = std::string(I18n::languageCode(lang)) + ":" + I18n::keyName(id);
      TEST_ASSERT_TRUE_MESSAGE(printfConversions(en) == printfConversions(text),
                               msg.c_str());
    }
    if (missing > 0) {
      std::string note = std::string(I18n::languageCode(lang)) + ": " +
                         std::to_string(missing) + " key(s) fall back to English";
      TEST_MESSAGE(note.c_str());
    }
  }

  // Runtime switching, English fallback and invalid values.
  I18n::setLanguage(I18n::Language::FR);
  TEST_ASSERT_EQUAL_STRING("Retour", I18n::tr(StrId::BTN_BACK));
  TEST_ASSERT_TRUE(I18n::getLanguage() == I18n::Language::FR);
  I18n::setLanguage(static_cast<uint8_t>(200));
  TEST_ASSERT_TRUE(I18n::getLanguage() == I18n::Language::EN);
  TEST_ASSERT_EQUAL_STRING("Back", I18n::tr(StrId::BTN_BACK));
  TEST_ASSERT_EQUAL_STRING("BTN_BACK", I18n::keyName(StrId::BTN_BACK));
  TEST_ASSERT_EQUAL_STRING("Français", I18n::languageName(I18n::Language::FR));
}

void test_settings_view_fr_screenshot(void) {
  TestDisplay display;
  MockInput input;
  BatteryMonitor battery;
  BatteryWidget widget(display.renderer, battery);
  AppSettings settings = AppSettings::defaults();
  settings.language = static_cast<uint8_t>(I18n::Language::FR);

  I18n::setLanguage(settings.language);
  SettingsView view(display, input, widget, nullptr /*frontlight*/, settings);
  view.run();
  I18n::setLanguage(I18n::Language::EN); // keep the other goldens in English

  saveBMP("test/golden/test_settings_view_fr.bmp", display.eink.getFrameBuffer(),
          display.getWidth(), display.getHeight());
  TEST_ASSERT_EQUAL(1, 1);
}

int main(int argc, char **argv) {
  UNITY_BEGIN();
  RUN_TEST(test_script_detector);
  RUN_TEST(test_i18n_helpers);
  RUN_TEST(test_i18n_tables);
#ifdef PLATFORM_NATIVE
  RUN_TEST(test_sd_font_catalogue);
  RUN_TEST(test_rich_text_parser);
  RUN_TEST(test_builtin_literata_rendering);
  RUN_TEST(test_battery_widget_screenshot);
  RUN_TEST(test_library_screenshot);
  RUN_TEST(test_library_with_epub);
  RUN_TEST(test_content_files_remove);
  RUN_TEST(test_library_delete_entry);
  RUN_TEST(test_library_delete_dialog_screenshot);
  RUN_TEST(test_library_capacity);
  RUN_TEST(test_library_sort_case_insensitive);
  RUN_TEST(test_library_full_screenshot);
  RUN_TEST(test_library_exact_capacity_not_full);
  RUN_TEST(test_library_full_fr_screenshot);
  RUN_TEST(test_settings_view_screenshot);
  RUN_TEST(test_settings_view_fr_screenshot);
  RUN_TEST(test_fonts_screenshot);
  RUN_TEST(test_external_fonts_screenshot);
  RUN_TEST(test_modal_dialog_screenshot);
  RUN_TEST(test_modal_dialog_long_text_screenshot);
  RUN_TEST(test_loading_widget_screenshot);
  RUN_TEST(test_error_widget_screenshot);
  RUN_TEST(test_sleep_cover_screenshot);
  RUN_TEST(test_sleep_cover_image_screenshot);
  RUN_TEST(test_story_player_screenshot);
  RUN_TEST(test_epub_page_render);
  RUN_TEST(test_epub_page_2_render);
  RUN_TEST(test_epub_exit_modal_render);
  RUN_TEST(test_epub_toc_modal_render);
  RUN_TEST(test_epub_toc_modal_x4pro_render);
  RUN_TEST(test_chapter_header_long_title_ellipsizing);
  RUN_TEST(test_epub_toc_and_reader_menu);
  RUN_TEST(test_gnk_epub_open);
  RUN_TEST(test_epub_bookmark_resume);
  RUN_TEST(test_epub_framebuffer_cache);
  RUN_TEST(test_epub_touch_disabled_navigation);
  RUN_TEST(test_choice_states_screenshot);
  RUN_TEST(test_choice_states_touch_screenshot);
  RUN_TEST(test_image_widget_screenshot);
  RUN_TEST(test_choice_reveal_interaction);
  RUN_TEST(test_choice_activation_skips_blink_when_touch_disabled);
  RUN_TEST(test_story_metadata_save_path);
  RUN_TEST(test_quick_menu_screenshot);
  RUN_TEST(test_quick_menu_disabled_choices_screenshot);
  // StreamingEpdFontFamily unit tests
  RUN_TEST(test_streaming_epd_font_family_load_plain);
  RUN_TEST(test_streaming_epd_font_family_load_regular_suffix);
  RUN_TEST(test_streaming_epd_font_family_fallback_chain);
  RUN_TEST(test_streaming_epd_font_family_all_styles);
  RUN_TEST(test_streaming_epd_font_family_missing_regular_fails);
  RUN_TEST(test_streaming_epd_font_family_bold_italic_fallback_order);
  RUN_TEST(test_streaming_epd_font_clear_cache);
  RUN_TEST(test_missing_bold_with_italic_present);
  RUN_TEST(test_display_manager_trim_history);
  RUN_TEST(test_sd_font_catalogue_family_detection);
  // Save manager & Menu modal tests
  RUN_TEST(test_save_manager_enk2_serialization);
  RUN_TEST(test_save_manager_streaming_large_save);
  RUN_TEST(test_checkpoint_then_save_main);
  RUN_TEST(test_save_manager_borrowed_snapshot);
  RUN_TEST(test_save_manager_concurrent_open_files);
  RUN_TEST(test_streaming_snapshot);
  RUN_TEST(test_psyphon_snapshot_and_corrupt_save_recovery);
  RUN_TEST(test_save_manager_universal_key_deduplication);
  RUN_TEST(test_save_manager_restart_clear);
  RUN_TEST(test_save_manager_tmp_recovery);
  RUN_TEST(test_auto_checkpoint_disabled_by_default);
  RUN_TEST(test_auto_checkpoint_pre_choice_and_rewind);
  RUN_TEST(test_checkpoint_borrowed_disk_backed);
  RUN_TEST(test_truncation_preserves_disk_history);
  RUN_TEST(test_save_manager_corrupt_size_caps_and_failed_write_prune);
  RUN_TEST(test_sdl_storage_virtual_save_path);
  RUN_TEST(test_story_random_reseeding);
  RUN_TEST(test_checkpoint_tag_parsing);
  RUN_TEST(test_runtime_error_modal_and_recovery);
  RUN_TEST(test_story_menu_full_screenshot);
  RUN_TEST(test_story_menu_no_checkpoints_screenshot);
  RUN_TEST(test_rewind_to_submenu_screenshot);
  RUN_TEST(test_confirm_restart_modal_screenshot);
  RUN_TEST(test_menu_modal_pagination_and_sizing);
  RUN_TEST(test_menu_modal_touch_page_up);
  RUN_TEST(test_menu_modal_paginated_screenshot);
  RUN_TEST(test_ink_display_manager_choice_overflow);
  RUN_TEST(test_ink_display_manager_ten_choices);
  RUN_TEST(test_scroll_short_turns_continuous);
  RUN_TEST(test_scroll_long_turn_roundtrip);
  RUN_TEST(test_scroll_image_partial_and_full_snap);
  RUN_TEST(test_offscreen_choice_navigation_and_confirm);
  RUN_TEST(test_scroll_extra_long_choices);
  RUN_TEST(test_scroll_font_and_margin_change_preserves_history);
  RUN_TEST(test_scroll_lazy_trim_preserves_turn_start);
  RUN_TEST(test_battery_percentage_interpolation);

  // X3 (792x528) Golden Screenshot Tests
  RUN_TEST(test_battery_widget_x3_screenshot);
  RUN_TEST(test_library_x3_screenshot);
  RUN_TEST(test_library_with_epub_x3);
  RUN_TEST(test_settings_view_x3_screenshot);
  RUN_TEST(test_fonts_x3_screenshot);
  RUN_TEST(test_external_fonts_x3_screenshot);
  RUN_TEST(test_modal_dialog_x3_screenshot);
  RUN_TEST(test_modal_dialog_long_text_x3_screenshot);
  RUN_TEST(test_loading_widget_x3_screenshot);
  RUN_TEST(test_error_widget_x3_screenshot);
  RUN_TEST(test_sleep_cover_x3_screenshot);
  RUN_TEST(test_sleep_cover_image_x3_screenshot);
  RUN_TEST(test_story_player_x3_screenshot);
  RUN_TEST(test_epub_page_x3_render);
  RUN_TEST(test_epub_page_2_x3_render);
  RUN_TEST(test_epub_exit_modal_x3_render);
  RUN_TEST(test_epub_toc_modal_x3_render);
  RUN_TEST(test_choice_states_x3_screenshot);
  RUN_TEST(test_choice_states_touch_x3_screenshot);
  RUN_TEST(test_quick_menu_x3_screenshot);
  RUN_TEST(test_quick_menu_disabled_choices_x3_screenshot);
  RUN_TEST(test_image_widget_x3_screenshot);
  RUN_TEST(test_story_menu_full_x3_screenshot);
  RUN_TEST(test_story_menu_no_checkpoints_x3_screenshot);
  RUN_TEST(test_rewind_to_submenu_x3_screenshot);
  RUN_TEST(test_confirm_restart_modal_x3_screenshot);

  // SerialFileServer C++ protocol & storage tests (test_serial_file_server.cpp)
  extern void test_serial_server_sync_before_onconnect_and_reconnect();
  extern void test_serial_server_upload_v2_coalesced_writes();
  extern void test_serial_server_upload_v1_legacy_compat();
  extern void test_serial_server_chunk_crc_retry_recovers();
  extern void test_serial_server_abort_and_crc_mismatch_preserve_existing_file();
  extern void test_serial_server_disk_errors_and_space_checks();
  extern void test_serial_server_spaces_in_path_list_download_delete();
  extern void test_serial_server_timeout_blank_lines_and_invalid_chunk_size();

  RUN_TEST(test_serial_server_sync_before_onconnect_and_reconnect);
  RUN_TEST(test_serial_server_upload_v2_coalesced_writes);
  RUN_TEST(test_serial_server_upload_v1_legacy_compat);
  RUN_TEST(test_serial_server_chunk_crc_retry_recovers);
  RUN_TEST(test_serial_server_abort_and_crc_mismatch_preserve_existing_file);
  RUN_TEST(test_serial_server_disk_errors_and_space_checks);
  RUN_TEST(test_serial_server_spaces_in_path_list_download_delete);
  RUN_TEST(test_serial_server_timeout_blank_lines_and_invalid_chunk_size);

  // Freestanding EenkCore library tests (test_eenk_core.cpp)
  extern void test_eenk_core_markup_and_tags();
  extern void test_eenk_core_meta_and_media_index();
  extern void test_eenk_core_package_planner();
  extern void test_eenk_core_pager();
  extern void test_eenk_core_save_store_enk3_and_enk2_upgrade();
  extern void test_eenk_core_story_runner();

  RUN_TEST(test_eenk_core_markup_and_tags);
  RUN_TEST(test_eenk_core_meta_and_media_index);
  RUN_TEST(test_eenk_core_package_planner);
  RUN_TEST(test_eenk_core_pager);
  RUN_TEST(test_eenk_core_save_store_enk3_and_enk2_upgrade);
  RUN_TEST(test_eenk_core_story_runner);
  RUN_TEST(test_ota_slot_desc_parse_and_cache_match);
  RUN_TEST(test_ota_slot_verify_image_stream);
#endif
  UNITY_END();
  return 0;
}
