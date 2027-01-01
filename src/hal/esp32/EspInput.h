#pragma once
#ifdef PLATFORM_ESP32

#include "hal/IInput.h"
#include <InputManager.h>

class EspInput : public IInput {
public:
  EspInput();
  ~EspInput() override = default;

  ButtonEvent pollInput() override;
  bool getTouchPosition(int &x, int &y) const override;
  uint32_t getLastActivityTime() const override { return _lastActivityMs; }
  void setAutoSleepTimeout(uint16_t seconds) override { _timeoutSec = seconds; }
  void resetActivityTimer() override;
  bool isConfirmHeld() override;

private:
  void mapNormalizedToPortrait(float nx, float ny, int &sx, int &sy) const;

  InputManager _input;
  uint32_t _lastActivityMs;
  uint16_t _timeoutSec;

  mutable bool _hasTap = false;
  mutable int _tapX = -1;
  mutable int _tapY = -1;
};

#endif // PLATFORM_ESP32
