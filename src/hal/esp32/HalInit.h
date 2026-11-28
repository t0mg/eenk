#pragma once
#ifdef PLATFORM_ESP32

#include "hal/IFrontlight.h"
class BatteryMonitor;

namespace HalInit {
    // Assert battery power-rail latches immediately at boot (before USB/Serial wait).
    void holdPowerRails();
    void earlyBootCheck();
    // True when the board's UP/recovery key was held at cold boot.
    bool recoveryRequested();
    void initHardware();
    bool mountSdForUpdater();
    void prepareForSleep();
    BatteryMonitor* createBatteryMonitor();
    IFrontlight* createFrontlight();
}

#endif // PLATFORM_ESP32
