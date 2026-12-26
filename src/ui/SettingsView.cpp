// eenk — SettingsView implementation (neubrutalist)
//
// Font ID allocations (must not clash with InkEngine 0/1, SystemUI 10/11,
// BatteryWidget 20):
//   NeuStyle::FONT_HEADING (12)  Syne Bold 10pt — headings and actions
//   30  ui_12       (normal body text in settings rows)
//   31  ui_bold_12  (bold labels)
//   33  ui_10       (small supplementary text)
//
// Display geometry (480 × 800 portrait):
//   Status bar:  y=0..39  (HeaderWidget::HEIGHT = 40)
//   List items:  y=40..  (ROW_H = 60 px each)
#include "SettingsView.h"
#include "../i18n/I18n.h"
#include <Utf8.h>

#include <algorithm>
#include <string>
#include "BatteryWidget.h"
#include "ListItemWidget.h"
#include "NeuStyle.h"
#include "QuickMenuWidget.h"
#include "SystemUI.h"
#include "eenk_version.h"
#include "os/BootManager.h"
#ifdef PLATFORM_ESP32
#include "fwupdate/SdFirmwareUpdate.h"
#endif
#include <cctype>
#include <cstring>

#include <cstdio>
#include <cstring>

#ifdef PLATFORM_ESP32
#include "HalInit.h"
#include <esp_sleep.h>
#endif

// Builtin font table (for display names in the font picker)
#include <BuiltinFonts.h>

#include <GfxRenderer.h>

#ifdef PLATFORM_ESP32
#include <Arduino.h>
#include <InputManager.h>
#include <esp_sleep.h>
#endif

static constexpr int kFontNormal = NeuStyle::FONT_BODY;
static constexpr int kFontBold = NeuStyle::FONT_BODY_BOLD;
static constexpr int kFontSmall = NeuStyle::FONT_SMALL;
static constexpr int kFontHeading = NeuStyle::FONT_HEADING;

static constexpr int ROW_H = NeuStyle::ROW_H;
static constexpr int LEFT_MARGIN = NeuStyle::MARGIN_X;

// Card inset from screen edges for bordered rows
static constexpr int CARD_INSET_X = 24;
static constexpr int CARD_INSET_Y = 8;

// ─── Helpers ─────────────────────────────────────────────────────────────────

// Map marginPx value (8/16/24/32) to a display string.
static const char *marginName(uint8_t px) {
  if (px <= 8)
    return I18n::tr(StrId::VAL_MARGIN_TIGHT);
  if (px <= 16)
    return I18n::tr(StrId::VAL_MARGIN_NORMAL);
  if (px <= 24)
    return I18n::tr(StrId::VAL_MARGIN_WIDE);
  return I18n::tr(StrId::VAL_MARGIN_EXTRA_WIDE);
}

// Map refreshInterval value (0/5/10/15/20) to a display string.
static const char *refreshName(uint8_t n) {
  if (n == 0)
    return I18n::tr(StrId::VAL_OFF);
  static char buf[48];
  snprintf(buf, sizeof(buf), I18n::tr(StrId::VAL_REFRESH_EVERY_FMT), (unsigned)n);
  return buf;
}

// Map sleepTimeoutSec to a display string.
static const char *sleepName(uint16_t sec) {
  if (sec == 0)
    return I18n::tr(StrId::VAL_NEVER);
  if (sec <= 60)
    return I18n::tr(StrId::VAL_SLEEP_1MIN);
  if (sec <= 120)
    return I18n::tr(StrId::VAL_SLEEP_2MIN);
  return I18n::tr(StrId::VAL_SLEEP_5MIN);
}

// ─── Construction / Destruction ──────────────────────────────────────────────

SettingsView::SettingsView(IDisplay &display, IInput &input,
                           BatteryWidget &battery, IFrontlight *frontlight,
                           AppSettings &settings)
    : _display(display), _input(input), _battery(battery),
      _frontlight(frontlight), _settings(settings) {}

SettingsView::~SettingsView() {}

// ─── run() ───────────────────────────────────────────────────────────────────

void SettingsView::rebuildVisibleRows() {
  _visibleCount = 0;
  _visibleRows[_visibleCount++] = SettingRow::STORY_FONT;
  _visibleRows[_visibleCount++] = SettingRow::CHOICE_FONT;
  _visibleRows[_visibleCount++] = SettingRow::OVERRIDE_FONT;
  _visibleRows[_visibleCount++] = SettingRow::MARGIN;
  _visibleRows[_visibleCount++] = SettingRow::FULL_REFRESH;
  _visibleRows[_visibleCount++] = SettingRow::SLEEP_TIMEOUT;
  _visibleRows[_visibleCount++] = SettingRow::LANGUAGE;
  if (_otherSlot.valid) {
    _visibleRows[_visibleCount++] = SettingRow::SWITCH_FIRMWARE;
  }
  _visibleRows[_visibleCount++] = SettingRow::SD_FIRMWARE_UPDATE;
  _visibleRows[_visibleCount++] = SettingRow::FIRMWARE_VERSION;
  if (_itemIndex >= _visibleCount) _itemIndex = _visibleCount - 1;
  if (_itemIndex < 0) _itemIndex = 0;
}

void SettingsView::run() {

  _fontCatalogue.scan();
  _currentFontIndex = 0;
  for (size_t i = 0; i < _fontCatalogue.getCount(); ++i) {
    const FontEntry &e = _fontCatalogue.getEntries()[i];
    const char *id =
        (e.builtinIndex != 255) ? kBuiltinFonts[e.builtinIndex].token : e.stem;
    if (strcmp(_settings.storyFont, id) == 0) {
      _currentFontIndex = (int)i;
      break;
    }
  }

  _otherSlot = ota_slot::OtaSlotInfo{};
#ifdef PLATFORM_ESP32
  SdFirmwareUpdate::probeOtherSlot(_otherSlot);
#endif
  rebuildVisibleRows();

  _itemIndex = 0;
  bool running = true;

#ifdef PLATFORM_ESP32
  // Drain stale button events from the previous screen's button press.
  {
    unsigned long drainUntil = millis() + 150;
    while (millis() < drainUntil) {
      _input.pollInput();
      delay(10);
    }
  }
#endif

  renderPage();

  while (running) {
    SystemUI::checkBatteryAndShutdown(_battery, _display);

    if (_battery.hasStateChanged()) {
      renderPage();
    }

    ButtonEvent ev = _input.pollInput();

    int touchX = -1, touchY = -1;
    if (_input.getTouchPosition(touchX, touchY) && touchX >= 0 && touchY >= 0) {
      _input.resetActivityTimer();
      int dispW = _display.getWidth();
      int dispH = _display.getHeight();

      FooterWidget footer;
      footer.btnBack = {true, I18n::tr(StrId::BTN_SAVE_EXIT), I18n::tr(StrId::BTN_BACK), false};
      footer.btnConfirm = {true, I18n::tr(StrId::BTN_CHANGE), I18n::tr(StrId::BTN_CONFIRM), true};
      footer.btnPrev = {true, I18n::tr(StrId::BTN_PREV), I18n::tr(StrId::BTN_PREV), false};
      footer.btnNext = {true, I18n::tr(StrId::BTN_NEXT), I18n::tr(StrId::BTN_NEXT), false};

      ButtonEvent touchEv = footer.getButtonEventAt(touchX, touchY, dispW, dispH);
      if (touchEv == ButtonEvent::BACK) {
        running = false;
        break;
      } else if (touchEv == ButtonEvent::CONFIRM) {
        ev = ButtonEvent::CONFIRM;
      } else if (touchEv == ButtonEvent::LEFT) {
        ev = ButtonEvent::LEFT;
      } else if (touchEv == ButtonEvent::RIGHT) {
        ev = ButtonEvent::RIGHT;
      } else {
        int rowTop = HeaderWidget::HEIGHT + CARD_INSET_Y;
        int rowBottom = dispH - FooterWidget::HEIGHT;
        if (touchY >= rowTop && touchY < rowBottom) {
          int clickedIdx = (touchY - rowTop) / ROW_H;
          if (clickedIdx >= 0 && clickedIdx < _visibleCount) {
            if (_itemIndex == clickedIdx) {
              ev = ButtonEvent::CONFIRM;
            } else {
              _itemIndex = clickedIdx;
              renderPage();
            }
          }
        }
      }
    }

    if (ev != ButtonEvent::NONE) {
      _input.resetActivityTimer();
    }

    if (ev == ButtonEvent::SWIPE_UP) {
      ev = ButtonEvent::DOWN;
    } else if (ev == ButtonEvent::SWIPE_DOWN) {
      ev = ButtonEvent::UP;
    }

    if (ev == ButtonEvent::TOP_EDGE_SWIPE) {
      QuickMenuWidget qm(_display, _input, _battery, _frontlight, _settings);
      QuickMenuAction act = qm.show();
      if (act == QuickMenuAction::SLEEP_DEVICE) {
        ev = ButtonEvent::SLEEP;
      } else {
        renderPage();
        continue;
      }
    }

    if (ev == ButtonEvent::NONE) {
#ifdef PLATFORM_ESP32
      delay(16);
#endif
      continue;
    }

    if (ev == ButtonEvent::BACK || ev == ButtonEvent::QUIT) {
      running = false;
      break;
    }

    if (ev == ButtonEvent::SLEEP) {
#ifdef PLATFORM_ESP32
      if (_dirty)
        _settings.save();

      {
        SystemUI ui(_display);
        ui.showSleepCover();
      }
      delay(500);
      HalInit::prepareForSleep();
      esp_deep_sleep_start();
#endif
      continue;
    }

    handleInput(ev);
  }

  // Persist if anything changed.
  if (_dirty) {
    _settings.save();
  }
}

// ─── renderPage()
// ─────────────────────────────────────────────────────────────

void SettingsView::renderPage() {
  _display.clear();

  HeaderWidget header(_display, _battery);
  header.render(I18n::tr(StrId::SET_TITLE), kFontHeading);

  int y = HeaderWidget::HEIGHT + CARD_INSET_Y;
  if (_visibleCount == 0) {
    rebuildVisibleRows();
  }

  for (int r = 0; r < _visibleCount; ++r) {
    SettingRow row = _visibleRows[r];
    bool selected = (_itemIndex == r);
    switch (row) {
    case SettingRow::STORY_FONT: {
      const char *val = I18n::tr(StrId::VAL_DEFAULT);
      if (_fontCatalogue.getCount() > 0) {
        val = _fontCatalogue.getEntries()[_currentFontIndex].displayName;
      }
      drawSettingsRow(y, I18n::tr(StrId::SET_STORY_FONT), val, selected);
      break;
    }
    case SettingRow::CHOICE_FONT: {
      const char *val =
          AppSettings::CHOICE_FONT_NAMES[_settings.choiceFontIndex];
      drawSettingsRow(y, I18n::tr(StrId::SET_CHOICE_FONT), val, selected);
      break;
    }
    case SettingRow::MARGIN: {
      const char *val = marginName(_settings.marginPx);
      drawSettingsRow(y, I18n::tr(StrId::SET_MARGIN), val, selected);
      break;
    }
    case SettingRow::FULL_REFRESH: {
      const char *val = refreshName(_settings.refreshInterval);
      drawSettingsRow(y, I18n::tr(StrId::SET_FULL_REFRESH), val, selected);
      break;
    }
    case SettingRow::SLEEP_TIMEOUT: {
      const char *val = sleepName(_settings.sleepTimeoutSec);
      drawSettingsRow(y, I18n::tr(StrId::SET_SLEEP_SAVE), val, selected);
      break;
    }
    case SettingRow::OVERRIDE_FONT: {
      const char *val = _settings.overrideStoryFont ? I18n::tr(StrId::VAL_ON) : I18n::tr(StrId::VAL_OFF);
      drawSettingsRow(y, I18n::tr(StrId::SET_OVERRIDE_FONT), val, selected);
      break;
    }
    case SettingRow::LANGUAGE: {
      const char *val = I18n::languageName(
          static_cast<I18n::Language>(_settings.language));
      drawSettingsRow(y, I18n::tr(StrId::SET_LANGUAGE), val, selected);
      break;
    }
    case SettingRow::SWITCH_FIRMWARE: {
      const char *val = _otherSlot.hasMeaningfulName() ? _otherSlot.projectName
                                                       : I18n::tr(StrId::VAL_OTHER_SLOT);
      drawSettingsRow(y, I18n::tr(StrId::SET_SWITCH_FIRMWARE), val, selected);
      break;
    }
    case SettingRow::SD_FIRMWARE_UPDATE: {
      drawSettingsRow(y, I18n::tr(StrId::SET_SD_FIRMWARE_UPDATE), "", selected);
      break;
    }
    case SettingRow::FIRMWARE_VERSION: {
      drawSettingsRow(y, I18n::tr(StrId::SET_FIRMWARE), EENK_VERSION_STR, selected);
      break;
    }
    default:
      break;
    }
    y += ROW_H;
  }

  renderFooter();

  _display.present();
}

// ─── renderFooter()
// ───────────────────────────────────────────────────────────

void SettingsView::renderFooter() {
  auto *r = _display.getRenderer();
  if (!r)
    return;

  FooterWidget footer;
  footer.btnBack = {true, I18n::tr(StrId::BTN_EXIT), I18n::tr(StrId::BTN_BACK)};
  SettingRow selectedRow =
      (_itemIndex >= 0 && _itemIndex < _visibleCount)
          ? _visibleRows[_itemIndex]
          : SettingRow::STORY_FONT;
  if (selectedRow == SettingRow::FIRMWARE_VERSION) {
    footer.btnConfirm = {false, "", "", false};
  } else if (selectedRow == SettingRow::SWITCH_FIRMWARE ||
             selectedRow == SettingRow::SD_FIRMWARE_UPDATE) {
    footer.btnConfirm = {true, I18n::tr(StrId::BTN_GO), I18n::tr(StrId::BTN_CONFIRM), true};
  } else {
    footer.btnConfirm = {true, I18n::tr(StrId::BTN_CHANGE), I18n::tr(StrId::BTN_CONFIRM), true};
  }
  footer.btnPrev = {true, I18n::tr(StrId::BTN_UP), I18n::tr(StrId::BTN_PREV)};
  footer.btnNext = {true, I18n::tr(StrId::BTN_DOWN), I18n::tr(StrId::BTN_NEXT)};
  footer.render(r, _display.getWidth(), _display.getHeight());
}

// ─── drawSettingsRow()
// ────────────────────────────────────────────────────────

void SettingsView::drawSettingsRow(int y, const char *label, const char *value,
                                   bool selected) {
  auto *r = _display.getRenderer();
  if (!r)
    return;

  int cardX = CARD_INSET_X;
  int cardY = y + CARD_INSET_Y / 2;
  int cardW = _display.getWidth() - 2 * CARD_INSET_X;
  int cardH = ROW_H - CARD_INSET_Y;

  ListItemWidget::draw(
      r, cardX, cardY, cardW, cardH, selected,
      [r, label, value, selected](int inX, int inY, int inW, int inH) {
        int labelH = r->getLineHeight(kFontHeading);
        int bodyH = r->getLineHeight(kFontNormal);

        // Convert label to uppercase for neubrutalist style
        char upperLabel[64];
        utf8SafeCopy(upperLabel, sizeof(upperLabel), label);
        I18n::toUpper(upperLabel);

        int labelX = inX + LEFT_MARGIN;
        int labelY = inY + (inH - labelH) / 2;

        if (selected) {
          // Selected: draw label inside a rounded pill badge
          int pillY = inY + (inH - NeuStyle::PILL_H) / 2;
          r->drawPill(kFontHeading, labelX, pillY, upperLabel,
                      NeuStyle::PILL_PADDING_X, NeuStyle::PILL_H,
                      NeuStyle::PILL_RADIUS, true);
        } else {
          // Normal: plain heading text
          r->drawText(kFontHeading, labelX, labelY, upperLabel, true);
        }

        // Value right-aligned within card
        // The value never starts before the end of the label (whose width
        // depends on the UI language) and is truncated if space runs out.
        if (value && value[0] != '\0') {
          int labelW = r->getTextWidth(kFontHeading, upperLabel);
          if (selected)
            labelW += 2 * NeuStyle::PILL_PADDING_X + 2 * NeuStyle::PILL_RADIUS;
          const int valueMinX = labelX + std::max(120, labelW + 16);
          const int valueMaxX = inX + inW - LEFT_MARGIN;
          std::string shown(value);
          int textW = r->getTextWidth(kFontNormal, value);
          if (textW > valueMaxX - valueMinX) {
            // An extra-long label can leave no room at all for the value.
            shown = (valueMaxX > valueMinX)
                        ? r->truncatedText(kFontNormal, value, valueMaxX - valueMinX)
                        : std::string();
            textW = r->getTextWidth(kFontNormal, shown.c_str());
          }
          int valueX = std::max(valueMinX, valueMaxX - textW);
          int valueY = inY + (inH - bodyH) / 2;
          r->drawText(kFontNormal, valueX, valueY, shown.c_str(), true);
        }
      });
}

// ─── handleInput()
// ────────────────────────────────────────────────────────────

void SettingsView::handleInput(ButtonEvent ev) {
  if (_visibleCount == 0) {
    rebuildVisibleRows();
  }

  // ── Navigation (UP, DOWN, LEFT, RIGHT all move the selection) ─────────────
  if (ev == ButtonEvent::UP || ev == ButtonEvent::LEFT) {
    _itemIndex = (_itemIndex - 1 + _visibleCount) % _visibleCount;
    renderPage();
    return;
  }
  if (ev == ButtonEvent::DOWN || ev == ButtonEvent::RIGHT) {
    _itemIndex = (_itemIndex + 1) % _visibleCount;
    renderPage();
    return;
  }

  // ── CONFIRM / SLEEP: cycle value or trigger action ─────────────────────────
  if (ev == ButtonEvent::CONFIRM || ev == ButtonEvent::SLEEP) {
    SettingRow row = _visibleRows[_itemIndex];
    switch (row) {
    case SettingRow::SWITCH_FIRMWARE: {
#ifdef PLATFORM_ESP32
      if (_dirty) {
        _settings.save();
        _dirty = false;
      }
      SdFirmwareUpdate::switchToOtherSlot(_display, _input);
      renderPage();
#endif
      return;
    }
    case SettingRow::SD_FIRMWARE_UPDATE: {
#ifdef PLATFORM_ESP32
      if (_dirty) {
        _settings.save();
        _dirty = false;
      }
      SdFirmwareUpdate::run(_display, _input, /*recoveryMode=*/false);
      SdFirmwareUpdate::probeOtherSlot(_otherSlot);
      rebuildVisibleRows();
      renderPage();
#endif
      return;
    }
    case SettingRow::FIRMWARE_VERSION:
      return; // Read-only
    case SettingRow::STORY_FONT:
      _dirty = true;
      if (_fontCatalogue.getCount() > 0) {
        _currentFontIndex = (_currentFontIndex + 1) % _fontCatalogue.getCount();
        const FontEntry &e = _fontCatalogue.getEntries()[_currentFontIndex];
        const char *id = (e.builtinIndex != 255)
                             ? kBuiltinFonts[e.builtinIndex].token
                             : e.stem;
        strncpy(_settings.storyFont, id, sizeof(_settings.storyFont));
        _settings.storyFont[sizeof(_settings.storyFont) - 1] = '\0';
      }
      break;
    case SettingRow::CHOICE_FONT:
      _dirty = true;
      _settings.choiceFontIndex = (uint8_t)((_settings.choiceFontIndex + 1) %
                                            AppSettings::CHOICE_FONT_COUNT);
      break;
    case SettingRow::MARGIN: {
      _dirty = true;
      static const uint8_t kMargins[] = {8, 16, 24, 32};
      static const int kMCount = 4;
      int cur = 1;
      for (int i = 0; i < kMCount; i++) {
        if (kMargins[i] == _settings.marginPx) {
          cur = i;
          break;
        }
      }
      _settings.marginPx = kMargins[(cur + 1) % kMCount];
      break;
    }
    case SettingRow::FULL_REFRESH: {
      _dirty = true;
      static const uint8_t kRefresh[] = {0, 5, 10, 15, 20};
      static const int kRCount = 5;
      int cur = 0;
      for (int i = 0; i < kRCount; i++) {
        if (kRefresh[i] == _settings.refreshInterval) {
          cur = i;
          break;
        }
      }
      _settings.refreshInterval = kRefresh[(cur + 1) % kRCount];
      break;
    }
    case SettingRow::SLEEP_TIMEOUT: {
      _dirty = true;
      static const uint16_t kSleep[] = {0, 60, 120, 300};
      static const int kSCount = 4;
      int cur = 0;
      for (int i = 0; i < kSCount; i++) {
        if (kSleep[i] == _settings.sleepTimeoutSec) {
          cur = i;
          break;
        }
      }
      _settings.sleepTimeoutSec = kSleep[(cur + 1) % kSCount];
      break;
    }
    case SettingRow::OVERRIDE_FONT:
      _dirty = true;
      _settings.overrideStoryFont = !_settings.overrideStoryFont;
      break;
    case SettingRow::LANGUAGE:
      // Applies immediately: the page below is redrawn in the new language.
      _dirty = true;
      _settings.language = static_cast<uint8_t>((_settings.language + 1) %
                                                I18n::kLanguageCount);
      I18n::setLanguage(_settings.language);
      break;
    default:
      break;
    }
    renderPage();
    return;
  }
}
