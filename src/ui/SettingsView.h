// eenk — SettingsView
// Single-panel settings menu for the Xteink X4 e-reader.
//
// Navigation:
//   UP / DOWN      — move between items
//   LEFT / RIGHT   — change the selected item's value
//   CONFIRM        — toggle setting / actuate selected action
//   BACK / QUIT    — exit settings
#pragma once
#include "hal/IDisplay.h"
#include "hal/IInput.h"
#include "os/AppSettings.h"
#include "FooterWidget.h"
#include "HeaderWidget.h"
#include "fwupdate/OtaSlotDesc.h"
#include "hal/IFrontlight.h"
#include "os/SdFontCatalogue.h"

class BatteryWidget;

enum class SettingRow {
    STORY_FONT,
    CHOICE_FONT,
    OVERRIDE_FONT,
    MARGIN,
    FULL_REFRESH,
    SLEEP_TIMEOUT,
    LANGUAGE,
    SWITCH_FIRMWARE,
    SD_FIRMWARE_UPDATE,
    FIRMWARE_VERSION,
    COUNT
};

class SettingsView {
public:
    SettingsView(IDisplay& display, IInput& input,
                 BatteryWidget& battery, IFrontlight* frontlight, AppSettings& settings);
    ~SettingsView();

    // Run the settings UI loop. Blocks until the user exits (BACK/QUIT).
    // Saves settings before returning.
    void run();

private:
    IDisplay&      _display;
    IInput&        _input;
    BatteryWidget& _battery;
    IFrontlight*   _frontlight;
    AppSettings&   _settings;

    int  _itemIndex = 0;   // selected index into _visibleRows
    bool _dirty     = false;
    SdFontCatalogue _fontCatalogue;
    int _currentFontIndex = 0;
    ota_slot::OtaSlotInfo _otherSlot;
    SettingRow _visibleRows[static_cast<int>(SettingRow::COUNT)] = {};
    int _visibleCount = 0;

    void rebuildVisibleRows();
    void renderPage();
    void renderFooter();
    void handleInput(ButtonEvent ev);

    // Shared helper: draw a settings row
    // label: left-side label, value: right-side current value string
    // selected: highlight this row
    void drawSettingsRow(int y, const char* label, const char* value, bool selected);


};
