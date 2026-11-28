#pragma once
#ifdef PLATFORM_ESP32

#include <BoardConfig.h>
#include "EspEinkDisplay.h"
#include "EspInput.h"
#include <FS.h>

#ifdef USE_SD_MMC
#include "EspSdmmcStorage.h"
#include <SD_MMC.h>
#ifndef SD_FS
#define SD_FS SD_MMC
#endif
using StorageType = EspSdmmcStorage;
#else
#include "EspSdStorage.h"
#include <SD.h>
#ifndef SD_FS
#define SD_FS SD
#endif
using StorageType = EspSdStorage;
#endif

class BatteryMonitor;

using DisplayType = EspEinkDisplay;
using InputType   = EspInput;

#define HAS_FRONTLIGHT FREEINK_CAP_FRONTLIGHT
#define HAS_TOUCH      FREEINK_CAP_TOUCH

#ifdef BOARD_HAS_PSRAM
#define HAS_FLASH_CACHE 0
#else
#define HAS_FLASH_CACHE 1
#endif

#endif // PLATFORM_ESP32
