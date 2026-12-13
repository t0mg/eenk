#ifdef PLATFORM_ESP32

#include "HalInit.h"
#include "HalTypes.h"
#include <Arduino.h>
#include <BatteryMonitor.h>
#include <BoardConfig.h>
#include <InputManager.h>
#include <PowerManager.h>
#include <driver/gpio.h>
#include <esp_sleep.h>
#include <esp_system.h>
#include <soc/soc_caps.h>

#if FREEINK_CAP_FRONTLIGHT
#include "EspFrontlight.h"
#endif

#if FREEINK_DEVICE_X3 && FREEINK_DEVICE_X4
#include <XteinkDetect.h>
#endif

namespace HalInit {

namespace {
bool s_recoveryRequested = false;
bool s_hardwareInitialized = false;
} // namespace

bool recoveryRequested() { return s_recoveryRequested; }

void holdPowerRails() {
  BoardConfig::holdPowerRails();
}

void verifyWakeupLongPress() {
  const esp_reset_reason_t resetReason = esp_reset_reason();
  if (resetReason != ESP_RST_DEEPSLEEP) {
    return;
  }

  const esp_sleep_wakeup_cause_t wakeupCause = esp_sleep_get_wakeup_cause();
  const bool isPowerButtonWake =
      (wakeupCause == ESP_SLEEP_WAKEUP_EXT1) ||
      (wakeupCause == ESP_SLEEP_WAKEUP_GPIO);
  if (!isPowerButtonWake) {
    return;
  }

  const int8_t powerPin = BoardConfig::ACTIVE.input.power;
  if (powerPin < 0) {
    return;
  }

  const bool activeHigh = BoardConfig::ACTIVE.input.powerActiveHigh;
  pinMode(powerPin, activeHigh ? INPUT_PULLDOWN : INPUT_PULLUP);
  const int pressedLevel = activeHigh ? HIGH : LOW;

  // Require the power button to remain held past kWakeHoldMs from app start
  // (~550-650 ms total physical press including ROM/bootloader) so brief
  // accidental presses in a pocket return immediately to deep sleep without
  // waking the display or peripherals.
  constexpr unsigned long kWakeHoldMs = 400;
  const unsigned long startMs = millis();
  const unsigned long targetMs = (startMs < kWakeHoldMs) ? kWakeHoldMs : (startMs + 50);

  while (millis() < targetMs) {
    if (digitalRead(powerPin) != pressedLevel) {
      prepareForSleep();
      esp_deep_sleep_start();
    }
    delay(10);
  }
}

void initHardware() {
  if (s_hardwareInitialized) {
    return;
  }
  s_hardwareInitialized = true;

  BoardConfig::holdPowerRails();
  BoardConfig::releaseSdRail();

#if FREEINK_DEVICE_X3 && FREEINK_DEVICE_X4
  bool isX3 = freeink::selectXteinkDevice();
  if (isX3) {
    Serial.println("[HalInit] Xteink X3 detected and profile selected.");
  } else {
    Serial.println("[HalInit] Xteink X4 detected and profile selected.");
  }
#else
  Serial.printf("[HalInit] Active board profile: %s\n", BoardConfig::ACTIVE.name);
#endif

  // Power on touch rail if gated by a GPIO (respecting polarity & clearing any sleep hold)
  const auto& t = BoardConfig::ACTIVE.touch;
  if (t.powerEnable >= 0) {
    gpio_hold_dis(static_cast<gpio_num_t>(t.powerEnable));
    pinMode(t.powerEnable, OUTPUT);
    digitalWrite(t.powerEnable, t.powerEnableActiveHigh ? HIGH : LOW);
  }
}

bool mountSdForUpdater() {
  static StorageType sd;
  return sd.begin();
}

void earlyBootCheck() {
  initHardware();

  // Only cold boots / wakes may enter SD recovery. A warm ESP.restart()
  // (e.g. post-flash reboot, story launch, or crash) must boot normally.
  const esp_reset_reason_t resetReason = esp_reset_reason();
  if (resetReason != ESP_RST_POWERON && resetReason != ESP_RST_DEEPSLEEP &&
      resetReason != ESP_RST_EXT) {
    Serial.printf("[Boot] Warm boot (reset reason %d): skipping SD recovery check.\n",
                  (int)resetReason);
    return;
  }

  InputManager im;
  im.begin();
  int pressedCount = 0;
  for (int i = 0; i < 5; i++) {
    im.update();
    if (im.isPressed(InputManager::BTN_UP)) {
      pressedCount++;
    }
    delay(10);
  }

  if (pressedCount >= 4) {
    Serial.println("[Boot] Recovery key (BTN_UP) held. Requesting SD recovery updater.");
    s_recoveryRequested = true;
  }
}

void prepareForSleep() {
#if SOC_PM_SUPPORT_EXT1_WAKEUP
  // Hold keep-alive power-rail latches (e.g. Sticky PWR_HOLD/PWR_LOCK, X4 Pro
  // GPIO1) HIGH through deep sleep so esp_sleep_config_gpio_isolate() does not
  // float them and drop battery power; peripheral rails are cut below.
  for (const int8_t pin : {BoardConfig::ACTIVE.power.latch0, BoardConfig::ACTIVE.power.latch1}) {
    if (pin < 0 || BoardConfig::latchConflictsWithBus(pin)) continue;
    const auto g = static_cast<gpio_num_t>(pin);
    gpio_hold_dis(g);
    pinMode(pin, OUTPUT);
    digitalWrite(pin, HIGH);
    gpio_hold_en(g);
  }
#endif
  freeink::PowerManager::powerDownRailsForSleep();
  freeink::PowerManager::waitForPowerButtonRelease();
  freeink::PowerManager::armPowerButtonWakeup();
  esp_sleep_config_gpio_isolate();
#if !FREEINK_MCU_C61
  gpio_deep_sleep_hold_en();
#endif
}

BatteryMonitor *createBatteryMonitor() { return new BatteryMonitor(); }

IFrontlight *createFrontlight() {
#if FREEINK_CAP_FRONTLIGHT
  if (BoardConfig::hasPwmFrontlight() || BoardConfig::hasI2cFrontlight()) {
    return new EspFrontlight();
  }
#endif
  return nullptr;
}

} // namespace HalInit

#endif // PLATFORM_ESP32
