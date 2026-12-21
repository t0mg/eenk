#pragma once
#include "../hal/IDisplay.h"
#include "../i18n/I18n.h"

class SleepCoverWidget {
public:
  static void show(IDisplay &display, const char *msg = Str::SLEEPING, const char *title = nullptr);
};
