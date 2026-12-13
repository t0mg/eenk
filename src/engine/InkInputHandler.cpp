#include "InkInputHandler.h"
#include "GfxRenderer.h"
#include "InkDisplayManager.h"
#include "InkEngine.h"
#include "InkStoryManager.h"
#include "os/AppSettings.h"
#include "ui/QuickMenuWidget.h"
#include "ui/SettingsView.h"
#include "ui/SystemUI.h"
#ifdef PLATFORM_ESP32
#include "fwupdate/SdFirmwareUpdate.h"
#endif

InkInputHandler::InkInputHandler(IInput &input) : _input(input) {}

InkInputHandler::~InkInputHandler() {}

void InkInputHandler::handleCommonNavigation(
    bool isStoryEnded, InkEngine &engine, InkDisplayManager &display,
    InkStoryManager &story, class IDisplay &IDisplay,
    struct AppSettings &settings, IFrontlight *frontlight,
    BatteryWidget *batteryWidget) {
  ButtonEvent ev = _input.pollInput();
  int touchX = -1, touchY = -1;
  bool hasTouchTap =
      _input.getTouchPosition(touchX, touchY) && touchX >= 0 && touchY >= 0;

  if (ev == ButtonEvent::NONE && !hasTouchTap)
    return;

  _input.resetActivityTimer();

  bool choicesRevealed = display.isChoicesRevealed();

  if (hasTouchTap) {
    if (settings.touchChoicesEnabled && choicesRevealed &&
        display.getNumChoices() > 0) {
      int clickedIdx = display.getChoiceIndexAtY(touchY);
      if (clickedIdx >= 0 && clickedIdx < display.getNumChoices()) {
        display.setSelectedChoice(clickedIdx);
        ev = ButtonEvent::CONFIRM;
      }
    }

    if (settings.touchScrollEnabled && ev != ButtonEvent::CONFIRM) {
      if (touchY < IDisplay.getHeight() / 3 && display.getScrollY() > 0) {
        display.pageUp();
        engine.requestRedraw();
        return;
      } else {
        if (!choicesRevealed) {
          display.pageDown();
          engine.requestRedraw();
          return;
        } else if (touchY > IDisplay.getHeight() * 2 / 3 &&
                   !display.isChoicesVisible()) {
          display.pageDown();
          engine.requestRedraw();
          return;
        }
      }
    }
  }

  if (ev == ButtonEvent::TOP_EDGE_SWIPE) {
    BatteryMonitor *dummyBm = nullptr;
    BatteryWidget stackBw(*IDisplay.getRenderer(), *dummyBm);
    BatteryWidget &bw = batteryWidget ? *batteryWidget : stackBw;
    QuickMenuWidget menu(IDisplay, _input, bw, frontlight, settings);
    QuickMenuAction action = menu.show();
    engine.reloadSettings();

    if (action == QuickMenuAction::SLEEP_DEVICE) {
      engine.setShouldSleep(true);
    } else if (action == QuickMenuAction::OPEN_SETTINGS) {
      SettingsView view(IDisplay, _input, bw, frontlight, settings);
      view.run();
      engine.reloadSettings();
    }
    engine.requestRedraw();
    return;
  }

  if (settings.touchScrollEnabled) {
    if (ev == ButtonEvent::SWIPE_DOWN) {
      display.pageUp();
      engine.requestRedraw();
      return;
    } else if (ev == ButtonEvent::SWIPE_UP) {
      display.pageDown();
      engine.requestRedraw();
      return;
    }
  }

  switch (ev) {
  case ButtonEvent::LEFT:
  case ButtonEvent::UP: {
    if (choicesRevealed && display.getNumChoices() > 0 &&
        display.getSelectedChoice() > 0 && display.isAnyChoiceVisible()) {
      display.setSelectedChoice(display.getSelectedChoice() - 1);
      display.scrollToSelectedChoice();
      engine.requestRedraw();
    } else {
      display.pageUp();
      engine.requestRedraw();
    }
    break;
  }
  case ButtonEvent::RIGHT:
  case ButtonEvent::DOWN: {
    if (!choicesRevealed) {
      display.pageDown();
      engine.requestRedraw();
    } else if (display.getNumChoices() > 0) {
      if (!display.isAnyChoiceVisible()) {
        display.pageDown();
        engine.requestRedraw();
      } else if (display.getSelectedChoice() < display.getNumChoices() - 1) {
        display.setSelectedChoice(display.getSelectedChoice() + 1);
        display.scrollToSelectedChoice();
        engine.requestRedraw();
      } else {
        display.setSelectedChoice(0);
        display.scrollToSelectedChoice();
        engine.requestRedraw();
      }
    }
    break;
  }
  case ButtonEvent::CONFIRM: {
    if (!choicesRevealed) {
      display.pageDown();
      engine.requestRedraw();
    } else if (display.getNumChoices() > 0) {
      if (!display.isSelectedChoiceVisible()) {
        // Jump straight back to the choice list without activating an off-screen choice.
        display.scrollToChoices();
        engine.requestRedraw();
      } else if (!isStoryEnded) {
        size_t chosenIdx = static_cast<size_t>(display.getSelectedChoice());
        display.flashChoiceActivation(story, settings,
                                      display.getSelectedChoice());
        if (engine.choose(chosenIdx)) {
          engine.incrementRefreshCount();
        }
      } else {
        showStoryMenu(engine, display, story, IDisplay, settings, frontlight,
                      batteryWidget);
      }
    }
    break;
  }
  case ButtonEvent::BACK:
  case ButtonEvent::QUIT: {
    showStoryMenu(engine, display, story, IDisplay, settings, frontlight,
                  batteryWidget);
    break;
  }
  case ButtonEvent::SLEEP:
    engine.setShouldSleep(true);
    break;
  default:
    break;
  }
}

void InkInputHandler::showStoryMenu(
    InkEngine &engine, InkDisplayManager &display, InkStoryManager &story,
    class IDisplay &IDisplay, struct AppSettings &settings,
    IFrontlight *frontlight, BatteryWidget *batteryWidget) {
  SystemUI ui(IDisplay);
  StorySaveManager &saveMgr = engine.getSaveManager();

  enum Action {
    EXIT_TO_MENU,
    REWIND_CHECKPOINT,
    REWIND_NAMED,
    RESTART_STORY,
    SWITCH_FIRMWARE
  };

  std::vector<std::string> menuOptions;
  std::vector<Action> optionActions;

  menuOptions.push_back("Save and exit");
  optionActions.push_back(EXIT_TO_MENU);

  if (saveMgr.hasUnnamedCheckpoint()) {
    menuOptions.push_back("Rewind to last checkpoint");
    optionActions.push_back(REWIND_CHECKPOINT);
  }

  if (saveMgr.hasNamedCheckpoints()) {
    menuOptions.push_back("Rewind to...");
    optionActions.push_back(REWIND_NAMED);
  }

  menuOptions.push_back("Restart story");
  optionActions.push_back(RESTART_STORY);

#ifdef PLATFORM_ESP32
  ota_slot::OtaSlotInfo otherSlot;
  if (SdFirmwareUpdate::probeOtherSlot(otherSlot)) {
    std::string switchItem = otherSlot.hasMeaningfulName()
                                 ? (std::string("Switch to ") + otherSlot.projectName)
                                 : std::string("Switch firmware");
    menuOptions.push_back(switchItem);
    optionActions.push_back(SWITCH_FIRMWARE);
  }
#endif

  int menuW = 0, menuH = 0;
  int choice = ui.showMenuModal(_input, "Story Menu", menuOptions, 0, "", 0, 0,
                                true, &menuW, &menuH);
  if (choice < 0 || choice >= static_cast<int>(optionActions.size())) {
    engine.requestRedraw();
    return;
  }

  Action action = optionActions[choice];
  switch (action) {
  case EXIT_TO_MENU: {
    // Free big UI/font caches and trim old scrollback BEFORE serializing
    // history so the serialized buffer allocates into a cleaner heap.
    // Safe because we return to the menu immediately after saving.
    display.clearChoices();
    display.trimOldHistory(kHistoryTargetLines);
    display.unloadStreamingFonts();
    std::vector<uint8_t> serializedHistory;
    StorySaveManager::serializeHistory(display.getHistory(), serializedHistory);
    display.clearHistory();

    size_t snapLen = engine.getSnapshotSize();
    bool saved = false;
    if (snapLen > 0) {
      saveMgr.saveMainProgressStreaming(
          snapLen, std::move(serializedHistory),
          [&engine](IFileWriter &w) -> size_t {
            return engine.getStoryManager().streamSnapshotTo(w);
          });
      saved = saveMgr.writeSaveFile(engine.getStorage());
    }
    if (!saved) {
      ui.showMessage("Save Failed", "Could not save progress.\nMemory is too low.");
    }
    engine.setShouldSleep(false);
    engine.setState(InkEngine::State::DONE);
    break;
  }
  case REWIND_CHECKPOINT: {
    if (ui.showConfirmDialog(_input, "Confirm Rewind",
                             "Are you sure you want to rewind to the last "
                             "checkpoint?\n\nCurrent "
                             "progress will be lost.",
                             "", menuW, menuH, false)) {
      int cpIdx = saveMgr.getUnnamedCheckpointIndex();
      if (cpIdx >= 0 && saveMgr.restoreCheckpoint(cpIdx, story, display, &engine.getStorage())) {
        saveMgr.writeSaveFile(engine.getStorage());
        engine.incrementRefreshCount();
        engine.setState(InkEngine::State::RUNNING_TEXT);
      }
    }
    break;
  }
  case REWIND_NAMED: {
    std::vector<std::pair<size_t, std::string>> namedCheckpoints;
    saveMgr.getNamedCheckpoints(namedCheckpoints);
    std::vector<std::string> submenuItems;
    for (const auto &nc : namedCheckpoints) {
      submenuItems.push_back(nc.second);
    }
    int subW = 0, subH = 0;
    int subChoice = ui.showMenuModal(_input, "Rewind to...", submenuItems,
                                     static_cast<int>(submenuItems.size()) - 1,
                                     "", menuW, menuH, false, &subW, &subH);
    if (subChoice >= 0 &&
        subChoice < static_cast<int>(namedCheckpoints.size())) {
      std::string confirmMsg = "Are you sure you want to rewind to \"" +
                               namedCheckpoints[subChoice].second +
                               "\"?\n\nProgress after this point will be lost.";
      if (ui.showConfirmDialog(_input, "Confirm Rewind", confirmMsg.c_str(), "",
                               subW, subH, false)) {
        size_t actualIdx = namedCheckpoints[subChoice].first;
        submenuItems.clear();
        submenuItems.shrink_to_fit();
        namedCheckpoints.clear();
        namedCheckpoints.shrink_to_fit();
        confirmMsg.clear();
        confirmMsg.shrink_to_fit();
        if (saveMgr.restoreCheckpoint(actualIdx, story, display, &engine.getStorage())) {
          saveMgr.writeSaveFile(engine.getStorage());
          engine.incrementRefreshCount();
          engine.setState(InkEngine::State::RUNNING_TEXT);
        }
      }
    }
    break;
  }
  case RESTART_STORY: {
    if (ui.showConfirmDialog(
            _input, "Confirm Restart",
            "Are you sure you want to restart ?\n\nProgress will be lost.", "",
            menuW, menuH, false)) {
      saveMgr.clearAll(engine.getStorage());
      display.clearHistory();
      display.clearChoices();
      display.setScrollY(0);
      story.createFreshRunner();
      engine.incrementRefreshCount();
      engine.setState(InkEngine::State::RUNNING_TEXT);
    }
    break;
  }
  case SWITCH_FIRMWARE: {
#ifdef PLATFORM_ESP32
    std::string prompt =
        otherSlot.hasMeaningfulName()
            ? (std::string("Save progress and boot ") + otherSlot.projectName +
               "?\n\nDevice will restart.")
            : std::string("Save progress and boot the other OTA slot?\n\nDevice "
                          "will restart.");
    if (ui.showConfirmDialog(_input, "Switch firmware?", prompt.c_str(), "",
                             menuW, menuH, false)) {
      display.clearChoices();
      display.trimOldHistory(kHistoryTargetLines);
      display.unloadStreamingFonts();
      std::vector<uint8_t> serializedHistory;
      StorySaveManager::serializeHistory(display.getHistory(), serializedHistory);
      display.clearHistory();

      size_t snapLen = engine.getSnapshotSize();
      bool saved = false;
      if (snapLen > 0) {
        saveMgr.saveMainProgressStreaming(
            snapLen, std::move(serializedHistory),
            [&engine](IFileWriter &w) -> size_t {
              return engine.getStoryManager().streamSnapshotTo(w);
            });
        saved = saveMgr.writeSaveFile(engine.getStorage());
      }
      if (!saved) {
        ui.showMessage("Save Failed",
                       "Could not save progress.\nSwitch cancelled.");
        engine.setShouldSleep(false);
        engine.setState(InkEngine::State::DONE);
        break;
      }
      if (!SdFirmwareUpdate::switchToOtherSlotImmediate(IDisplay)) {
        ui.showMessage("Switch Failed",
                       "Other firmware is corrupted or\nOTA switch failed.");
        engine.setShouldSleep(false);
        engine.setState(InkEngine::State::DONE);
      }
    }
#endif
    break;
  }
  }

  if (engine.getState() == InkEngine::State::WAITING_INPUT ||
      engine.getState() == InkEngine::State::STORY_ENDED) {
    engine.requestRedraw();
  }
}

void InkInputHandler::tickWaitingInput(
    InkEngine &engine, InkDisplayManager &display, InkStoryManager &story,
    class IDisplay &IDisplay, struct AppSettings &settings,
    IFrontlight *frontlight, BatteryWidget *batteryWidget) {
  handleCommonNavigation(false, engine, display, story, IDisplay, settings,
                         frontlight, batteryWidget);
}

void InkInputHandler::tickStoryEnded(
    InkEngine &engine, InkDisplayManager &display, InkStoryManager &story,
    class IDisplay &IDisplay, struct AppSettings &settings,
    IFrontlight *frontlight, BatteryWidget *batteryWidget) {
  handleCommonNavigation(true, engine, display, story, IDisplay, settings,
                         frontlight, batteryWidget);
}
