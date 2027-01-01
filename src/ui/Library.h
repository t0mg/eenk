// eenk — Library
// Scrollable content browser shown in MENU boot mode.
// Scans /stories/, /books/, and root on the SD card for .bin and .epub files,
// displays title/author/size, and lets the user select content to launch or
// navigate to settings.
//
// run() blocks until:
//   - The user selects an item  → sets BootManager and reboots
//     (holding CONFIRM for LONG_PRESS_MS instead offers to delete the item)
//   - The user presses RIGHT or BACK → returns false (caller shows
//   SettingsView)
#pragma once
#include "FooterWidget.h"
#include "HeaderWidget.h"
#include "NeuStyle.h"
#include "hal/IDisplay.h"
#include "hal/IFrontlight.h"
#include "hal/IInput.h"
#include "os/AppSettings.h"
#include <cstddef>
#include <cstdint>
#include <functional>
#include <type_traits>


class BatteryWidget;

// Upper bound of the story list, per target (set in platformio.ini).
// The real capacity is chosen at runtime from the free heap (see
// Library::allocateEntries), never above this cap and never below
// Library::MIN_STORIES unless memory is really exhausted.
#ifndef EENK_MAX_STORIES_CAP
#define EENK_MAX_STORIES_CAP 32
#endif
// Internal heap kept free for rendering, thumbnails and the serial server
// while the library is open (only used when the list cannot go to PSRAM).
#ifndef EENK_LIBRARY_HEAP_RESERVE
#define EENK_LIBRARY_HEAP_RESERVE (64 * 1024)
#endif

class Library {
public:
  Library(IDisplay &display, IInput &input, BatteryWidget &battery,
          IFrontlight *frontlight, AppSettings &settings);
  virtual ~Library();
  Library(const Library &) = delete;
  Library &operator=(const Library &) = delete;

  // Run the story library loop. Blocks until the user selects a game
  // (which sets BootManager and reboots) or presses RIGHT/BACK to go to
  // settings. Returns false if user pressed RIGHT or BACK (wants settings).
  // Never returns on game launch (reboots inside).
  bool run();

  void setNeedsFullRefresh(bool needs) { _needsFullRefresh = needs; }
  void setBackgroundTask(std::function<bool()> task) { _backgroundTask = task; }

protected:
  IDisplay &_display;
  IInput &_input;
  BatteryWidget &_battery;
  IFrontlight *_frontlight;
  AppSettings &_settings;

public:
  // Plain data, public so file-local helpers (allocation, qsort comparator)
  // can name it.
  struct StoryEntry {
    char path[128] = {};         // "/eenk/filename.bin" or "/books/book.epub"
    char title[64] = {};         // From metadata or derived from filename
    char author[32] = {};        // From metadata or empty
    uint32_t sizeBytes = 0;     // File size in bytes
    bool hasSave = false;           // Has a save in /.eenk_saves/<stem>.sav
    bool isCurrentlyLoaded = false; // Path matches NVS boot.story_path
    bool hasMetadata = false;       // Whether eenk header was found
    enum class ContentType : uint8_t {
      INK_STORY = 0,
      EPUB_BOOK = 1,
    } contentType = ContentType::INK_STORY;
    uint32_t thumbOffset = 0;   // Optional thumbnail offset in .media sidecar
    uint32_t thumbSize = 0;     // Optional thumbnail size
    uint16_t thumbW = 0;
    uint16_t thumbH = 0;
    char thumbPath[128] = {};    // EPUB cached thumbnail path
  };
  // _entries is released with free() and sorted with qsort(): StoryEntry
  // must stay plain data (no std::string or other owning members).
  static_assert(std::is_trivially_copyable_v<StoryEntry> &&
                    std::is_trivially_destructible_v<StoryEntry>,
                "StoryEntry must stay trivially copyable and destructible");

protected:
  static constexpr int MAX_STORIES_CAP = EENK_MAX_STORIES_CAP;
  static constexpr int MIN_STORIES = 32;
  static constexpr int ITEM_H = 172; // px per story list entry
  // floor((800 - HeaderWidget::HEIGHT - FooterWidget::HEIGHT) / ITEM_H)
  static constexpr int VISIBLE_ITEMS = 4;
  static constexpr int DISPLAY_W = 480;
  static constexpr int DISPLAY_H = 800;
  static constexpr int CARD_MARGIN_LEFT = 16;
  static constexpr int RIGHT_GUTTER_W = 44;
  static constexpr int LIST_TOP_Y = HeaderWidget::HEIGHT + 2;
  static constexpr int ITEM_MARGIN_X =
      12; // left/right text margin within an entry
  // Holding CONFIRM (the OPEN button) this long asks to delete the selection.
  static constexpr uint32_t LONG_PRESS_MS = 2000;

  void parseThumbMetadata(StoryEntry &e);
  void parseEpubThumbCache(StoryEntry &e);
  // SystemUI 10/11, or BatteryWidget 20).
  static constexpr int FONT_NORMAL = NeuStyle::FONT_BODY;      // 10
  static constexpr int FONT_BOLD   = NeuStyle::FONT_BODY_BOLD; // 11
  static constexpr int FONT_SMALL  = NeuStyle::FONT_SMALL;     // 13

  StoryEntry *_entries = nullptr; // _capacity entries, heap or PSRAM
  int _capacity = 0;               // chosen at runtime, <= MAX_STORIES_CAP
  bool _listTruncated = false;     // scan stopped because the list was full
  int _numEntries = 0;
  int _selectedIndex = 0;
  int _scrollOffset = 0;
  bool _firstRender = true;
  bool _needsFullRefresh = true;
  std::function<bool()> _backgroundTask = nullptr;

  // ── Private helpers ───────────────────────────────────────────────────────

  // Populate _entries[] by scanning the SD card (or local stories/ dir on
  // native).
  virtual void scanSD();

  // Focus the currently loaded story (if any) in the list and scroll it into
  // view.
  void focusLoadedStory();

  // Allocate _entries with the largest capacity the free memory allows
  // (PSRAM first when the board has it), between MIN_STORIES and
  // MAX_STORIES_CAP. Returns the capacity.
  int allocateEntries();

  // Reset every slot of _entries to an empty StoryEntry.
  void clearEntries();

  // Sort _entries[0.._numEntries) alphabetically by title (qsort).
  void sortEntries();

  // End of a scan: flag a full list (shown in the header), sort, focus the
  // loaded story. Called by scanSD(); test subclasses call it too.
  void finishScan();

  // Derive a human-readable title from a raw filename: strip ".bin", replace
  // underscores and hyphens with spaces, capitalise first letter.
  static void titleFromFilename(const char *filename, char *outTitle,
                                size_t outLen);

  // Derive title from full path: if filename is generic (main.bin), use parent
  // directory name.
  static void titleFromPath(const char *storyPath, char *outTitle,
                            size_t outLen);

  // Format a byte count as a compact human-readable string: "3 KB", "1.2 MB".
  static void formatSize(uint32_t bytes, char *out, size_t outLen);

  // ── Rendering ─────────────────────────────────────────────────────────────

  // Full-screen redraw.
  void render();

  // Draw one story row at vertical position yPos.
  // index: entry index in _entries[]; selected: true if currently highlighted.
  void renderEntry(int index, int yPos, bool selected);

  // Draw "No stories found" centered message.
  void renderEmpty();

  // Draw the bottom hint bar showing available button actions.
  void renderFooter();

  // ── Actions ───────────────────────────────────────────────────────────────

  // Adjust _scrollOffset so _selectedIndex is always visible.
  void clampScroll();

  // Set BootManager state and reboot into INK_RUNTIME for entry at index.
  void launchStory(int index);

  // Called right after CONFIRM: waits while the button stays down and returns
  // true once it has been held LONG_PRESS_MS (false on an early release).
  bool isLongConfirmPress();

  // Asks for confirmation, then deletes the entry at index (file, save,
  // .media sidecar / EPUB cache not shared with another entry) and rescans.
  // Cancelling leaves everything as is. The caller redraws the list.
  void promptDeleteEntry(int index);
};
