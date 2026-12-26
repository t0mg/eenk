#include "SystemUI.h"
#include "../i18n/I18n.h"
#include "../hal/IInput.h"
#include "FooterWidget.h"
#include "HeaderWidget.h"
#include <cstdio>
#include <string>
#include <vector>

#include "BatteryWidget.h"
#include <GfxRenderer.h> // from Papyrix

#include "NeuStyle.h"

#ifdef PLATFORM_ESP32
#include "HalInit.h"
#include <InputManager.h>
#include <esp_sleep.h>
extern BatteryWidget *batteryWidget;
#endif

SystemUI::SystemUI(IDisplay &display) : _display(display) {}

SystemUI::~SystemUI() {}

#include "SleepCoverWidget.h"
#include "LoadingWidget.h"
#include "ModalDialogWidget.h"
#include "MenuModalWidget.h"

void SystemUI::showMessage(const char *title, const char *message) {
  LoadingWidget::showMessage(_display, title, message);
}

void SystemUI::showLoading(const char *title, float progress) {
  LoadingWidget::show(_display, title, progress);
}

void SystemUI::showSleepCover(const char *msg, const char *title) {
  SleepCoverWidget::show(_display, msg, title);
}

bool SystemUI::showConfirmDialog(IInput &input, const char *title,
                                 const char *message, const char *headerTitle,
                                 int minWidth, int minHeight,
                                 bool drawHalftone) {
#ifdef PLATFORM_ESP32
  return ModalDialogWidget::show(_display, input, batteryWidget, title, message,
                                 headerTitle, minWidth, minHeight,
                                 drawHalftone);
#else
  return ModalDialogWidget::show(_display, input, nullptr, title, message,
                                 headerTitle, minWidth, minHeight,
                                 drawHalftone);
#endif
}

int SystemUI::showMenuModal(IInput &input, const char *title,
                            const std::vector<std::string> &items,
                            int initialSelection, const char *headerTitle,
                            int minWidth, int minHeight, bool drawHalftone,
                            int *outW, int *outH,
                            int maxItemsPerPage, int itemMinHeight) {
#ifdef PLATFORM_ESP32
  return MenuModalWidget::show(_display, input, batteryWidget, title, items,
                               initialSelection, headerTitle, minWidth,
                               minHeight, drawHalftone, outW, outH,
                               maxItemsPerPage, itemMinHeight);
#else
  return MenuModalWidget::show(_display, input, nullptr, title, items,
                               initialSelection, headerTitle, minWidth,
                               minHeight, drawHalftone, outW, outH,
                               maxItemsPerPage, itemMinHeight);
#endif
}

void SystemUI::checkBatteryAndShutdown(class BatteryWidget &battery,
                                       class IDisplay &display) {
  battery.tick();
  // Shutdown if battery is critically low (e.g. <= 2%) and not charging.
  if (battery.getPercentage() <= 2 && !battery.isCharging()) {
#ifdef PLATFORM_ESP32
    SystemUI ui(display);
    ui.showSleepCover(I18n::tr(StrId::BATTERY_DEPLETED));
    // Give e-ink time to finish updating
    delay(500);
    HalInit::prepareForSleep();
    esp_deep_sleep_start();
#else
    printf("Native: Battery depleted, would power off.\n");
    exit(0);
#endif
  }
}
