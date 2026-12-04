#pragma once

#include "hal/IDisplay.h"
#include "os/AppSettings.h"
#include "ui/StoryMetadata.h"
#include <deque>
#include <vector>
#include <string>
#include <TextBlock.h>
#include <eenk/EenkMarkup.h>
#include <eenk/EenkPager.h>
#include <runner.h>

class InkStoryManager;

// Shared scrollback limits (wrapped lines).
// Single source of truth for InkEngine (turn-build trimming) and
// InkDisplayManager (lazy trim-on-scroll).
// On no-PSRAM targets (X3/X4), steady-state target/hard max stay at 50/75
// to preserve snapshot RAM headroom, while absoluteMax allows a single
// unread long turn to open at its beginning and shrink lazily as read.
#if defined(BOARD_HAS_PSRAM)
static constexpr size_t kHistoryTargetLines = 300;
static constexpr size_t kHistoryHardMaxLines = 500;
static constexpr size_t kHistoryAbsoluteMaxLines = 700;
#elif defined(PLATFORM_NATIVE)
static constexpr size_t kHistoryTargetLines = 800;
static constexpr size_t kHistoryHardMaxLines = 1200;
static constexpr size_t kHistoryAbsoluteMaxLines = 1600;
#else
static constexpr size_t kHistoryTargetLines = 50;
static constexpr size_t kHistoryHardMaxLines = 75;
static constexpr size_t kHistoryAbsoluteMaxLines = 150;
#endif

struct WrappedLine {
    TextBlock block;
    bool isOld = false;
    bool isImage = false;
    std::string imagePath = "";
    int imageHeight = 0;
    bool endOfParagraph = false;
    int getHeight(class GfxRenderer* renderer) const;
};

class InkDisplayManager {
public:
    InkDisplayManager(IDisplay& display);
    ~InkDisplayManager();

    void applySettings(const AppSettings& settings);
    void resolveAndApplyFont(const StoryMetadata& meta, const char* storyBase, const char* storyDir);

    void clearHistory();
    void trimHistory(size_t targetLines, size_t hardMaxLines = 0);
    // Evict only old (previous-turn) lines down to targetLines.
    // Safe to call mid-turn while new content is still being appended.
    void trimOldHistory(size_t targetLines);
    // Evict lines completely above the viewport while history exceeds targetLines.
    // Adjusts scrollY, maxScrollY, and page history so viewport stays stable.
    void trimScrolledAbove(size_t targetLines = kHistoryTargetLines);
    void addWrappedLine(const WrappedLine& line);
    void addParagraph(const eenk::Paragraph& paragraph, int imageHeight = 0);
    void popOldestLine();
    size_t getHistorySize() const { return _wrappedLines.size(); }
    std::deque<WrappedLine>& getHistory() { return _wrappedLines; }
    void markHistoryOld();
    void clearFontCache();
    void unloadStreamingFonts();

    void collectChoices(ink::runtime::runner& runner);
    void clearChoices();
    int getChoicesHeight() const;

    int getScrollY() const { return _scrollY; }
    void setScrollY(int scrollY) { _scrollY = scrollY; }
    int getMaxScrollY() const { return _maxScrollY; }
    void doAutoScroll(int newLinesCount, bool showChoices);

    void setScrollToBottom();
    void scrollToSelectedChoice();
    // Jump directly to the choice list (used by CONFIRM when choices are off-screen).
    void scrollToChoices();

    // True when at bottom or all choices are fully visible (hides down-triangle).
    bool isChoicesVisible() const;
    // True when at least one revealed choice block is visible in the viewport.
    bool isAnyChoiceVisible() const;
    // True when the currently selected revealed choice block is visible in the viewport.
    bool isSelectedChoiceVisible() const;
    // True when all revealed choices fit completely within the viewport.
    bool isAllChoicesVisible() const;
    // True when the last narrative line is visible within the viewport.
    bool isNarrativeEndReached() const;
    bool isChoicesRevealed() const { return _choicesRevealed; }
    void setChoicesRevealed(bool revealed) { _choicesRevealed = revealed; }
    void revealChoices();
    void updateMaxScrollY();
    int getIndicatorHeight() const;

    // Whole-line full-page turns and exact DOWN->UP round-trip history.
    int getAvailableHeight() const;
    int getNarrativeHeight() const;
    int getOldLinesHeight() const;
    std::vector<int> getLineStartOffsets() const;
    int computeNextPageTop() const;
    int computePrevPageTop() const;
    void pageDown();
    void pageUp();
    void pushPageHistory(int scrollY);
    bool popPageHistory(int& out);
    void clearPageHistory();
    void adjustPageHistory(int delta);
    int snapDownToLine(int rawTarget) const;
    int snapUpToLine(int rawTarget) const;

    void redraw(InkStoryManager& storyManager, AppSettings& settings, int& refreshCount);

    struct ChoiceLayout {
        int marginY;
        int choiceLineHeight;
        int choicePadding;
        int minChoiceHeight;
    };
    ChoiceLayout getChoiceLayout(class GfxRenderer* renderer) const;
    int getChoiceBlockHeight(const ChoiceLayout& l, int numLines) const;

    int getNumChoices() const { return _numChoices; }
    void setSelectedChoice(int index) { _selectedChoice = index; }
    int getSelectedChoice() const { return _selectedChoice; }
    void setBlinkingChoice(int index) { _blinkingChoice = index; }
    int getBlinkingChoice() const { return _blinkingChoice; }
    void flashChoiceActivation(InkStoryManager& storyManager, AppSettings& settings, int choiceIdx);
    
    // Y-coordinate mapping for touch interactions
    int getChoiceIndexAtY(int y) const;
    void setupStoryEndedChoices();
#ifdef PIO_UNIT_TESTING
    void setupTestChoices(const std::vector<std::string>& choices);
#endif

private:
    IDisplay& _display;
    AppSettings _settings = AppSettings::defaults();
    class StreamingEpdFontFamily* _streamingFamily = nullptr;
    
    std::deque<WrappedLine> _wrappedLines;
    
    std::vector<std::string> _choiceText;
    std::vector<std::vector<TextBlock>> _wrappedChoices;
    int   _numChoices       = 0;
    int   _selectedChoice   = 0;
    int   _blinkingChoice   = -1;

    static constexpr size_t kMaxPageHistory = eenk::PageHistory::kMaxEntries;
    int _scrollY = 0;
    int _maxScrollY = 0;
    // Fixed-size back-stack of visited page-top scrollY values for exact UP return
    // (zero heap allocations). Adjusted on trimScrolledAbove(); cleared on new turn
    // or font/margin change.
    eenk::PageHistory _pageHistory;

    bool _choicesRevealed = true;

    void rewrapChoices();
};
