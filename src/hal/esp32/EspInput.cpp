#ifdef PLATFORM_ESP32

#include "EspInput.h"
#include <Arduino.h>
#include <BoardConfig.h>
#include <cmath>
#include <cstdlib>

EspInput::EspInput() : _lastActivityMs(millis()), _timeoutSec(0) {
  _input.begin();
}

void EspInput::resetActivityTimer() {
  _lastActivityMs = millis();
}

bool EspInput::isConfirmHeld() {
  // A CONFIRM issued by a dedicated power button (see pollInput) is only
  // reported after release, so it never counts as held here.
  const auto style = BoardConfig::ACTIVE.inputStyle;
  const int confirmPin = BoardConfig::ACTIVE.input.confirm;
  bool held = false;
  if (style == BoardConfig::InputStyle::XteinkAdcLadder) {
    // Resistor ladder: only InputManager can decode which key is down.
    _input.update();
    held = _input.isPressed(InputManager::BTN_CONFIRM);
  } else if (style == BoardConfig::InputStyle::DigitalConfirmPowerHold) {
    held = false; // Confirm shares the power key: holding it means sleep
  } else if (confirmPin >= 0) {
    // Dedicated active-low GPIO key (X4 Classic, ...): read the level itself
    // rather than InputManager's debounced event state.
    held = digitalRead(confirmPin) == LOW;
  }
  if (held)
    _lastActivityMs = millis();
  return held;
}

bool EspInput::getTouchPosition(int &x, int &y) const {
  if (_hasTap) {
    x = _tapX;
    y = _tapY;
    _hasTap = false;
    const_cast<EspInput *>(this)->_lastActivityMs = millis();
    return true;
  }
  x = -1;
  y = -1;
  return false;
}

void EspInput::mapNormalizedToPortrait(float nx, float ny, int &sx, int &sy) const {
  // Panel-native frame is landscape (displayWidth x displayHeight, e.g. 800x480).
  // GfxRenderer::Portrait maps logical (sX, sY) -> panel (pX = sY, pY = H - 1 - sX),
  // so the inverse maps normalized panel (nx, ny) -> logical Portrait (sX, sY):
  //   sX = (1 - ny) * (logicalWidth - 1)
  //   sY = nx * (logicalHeight - 1)
  const int logicalW = BoardConfig::ACTIVE.displayHeight;
  const int logicalH = BoardConfig::ACTIVE.displayWidth;
  sx = static_cast<int>((1.0f - ny) * static_cast<float>(logicalW - 1) + 0.5f);
  sy = static_cast<int>(nx * static_cast<float>(logicalH - 1) + 0.5f);
  if (sx < 0) sx = 0;
  if (sx >= logicalW) sx = logicalW - 1;
  if (sy < 0) sy = 0;
  if (sy >= logicalH) sy = logicalH - 1;
}

ButtonEvent EspInput::pollInput() {
  ButtonEvent ev = ButtonEvent::NONE;

  const auto style = BoardConfig::ACTIVE.inputStyle;
  const int powerPin = BoardConfig::ACTIVE.input.power;
  const int powerActiveLevel = BoardConfig::ACTIVE.input.powerActiveHigh ? HIGH : LOW;

  // On boards with a dedicated power button (not shared with confirm),
  // short press = CONFIRM, hold > 1s = SLEEP.
  if (style != BoardConfig::InputStyle::DigitalConfirmPowerHold &&
      powerPin >= 0 && digitalRead(powerPin) == powerActiveLevel) {
    unsigned long start = millis();
    while (digitalRead(powerPin) == powerActiveLevel) {
      if (millis() - start > 1000) {
        while (digitalRead(powerPin) == powerActiveLevel) {
          delay(10);
        }
        ev = ButtonEvent::SLEEP;
        break;
      }
      delay(10);
    }
    if (ev != ButtonEvent::SLEEP) {
      ev = ButtonEvent::CONFIRM;
    }
  } else {
    _input.update();

    if (_input.wasPressed(InputManager::BTN_POWER)) {
      ev = ButtonEvent::SLEEP;
    } else if (_input.wasPressed(InputManager::BTN_UP)) {
      ev = ButtonEvent::UP;
    } else if (_input.wasPressed(InputManager::BTN_DOWN)) {
      ev = ButtonEvent::DOWN;
    } else if (_input.wasPressed(InputManager::BTN_LEFT)) {
      ev = ButtonEvent::LEFT;
    } else if (_input.wasPressed(InputManager::BTN_RIGHT)) {
      ev = ButtonEvent::RIGHT;
    } else if (_input.wasPressed(InputManager::BTN_CONFIRM)) {
      ev = ButtonEvent::CONFIRM;
    } else if (_input.wasPressed(InputManager::BTN_BACK)) {
      ev = ButtonEvent::QUIT;
    }

    if (ev == ButtonEvent::NONE && _input.hasTouch()) {
      if (_input.wasTouchActivity()) {
        _lastActivityMs = millis();
      }

      if (_input.wasHomeKeyPressed()) {
        ev = ButtonEvent::QUIT;
      } else {
        float nx0 = 0.0f, ny0 = 0.0f, nx1 = 0.0f, ny1 = 0.0f;
        if (_input.wasSwipe(nx0, ny0, nx1, ny1)) {
          int sx0 = 0, sy0 = 0, sx1 = 0, sy1 = 0;
          mapNormalizedToPortrait(nx0, ny0, sx0, sy0);
          mapNormalizedToPortrait(nx1, ny1, sx1, sy1);
          const int dx = sx1 - sx0;
          const int dy = sy1 - sy0;
          const int logicalH = BoardConfig::ACTIVE.displayWidth;

          if (std::abs(dy) > std::abs(dx)) {
            if (dy > 0) {
              ev = (sy0 < 60) ? ButtonEvent::TOP_EDGE_SWIPE : ButtonEvent::SWIPE_DOWN;
            } else {
              // On touch devices without a capacitive Home key or physical BACK button
              // (e.g. Seeed Sticky), swiping up from the bottom edge acts as BACK/Menu.
              const bool noBackOrHome = !BoardConfig::ACTIVE.touch.hasHomeKey &&
                                        BoardConfig::ACTIVE.input.back < 0;
              ev = (noBackOrHome && sy0 > logicalH - 60) ? ButtonEvent::BACK
                                                         : ButtonEvent::SWIPE_UP;
            }
          } else {
            ev = (dx > 0) ? ButtonEvent::SWIPE_RIGHT : ButtonEvent::SWIPE_LEFT;
          }
        } else if (_input.wasTouchTap(nx0, ny0)) {
          mapNormalizedToPortrait(nx0, ny0, _tapX, _tapY);
          _hasTap = true;
          _lastActivityMs = millis();
        }
      }
    }
  }

  if (ev != ButtonEvent::NONE || _hasTap) {
    _lastActivityMs = millis();
  } else if (_timeoutSec > 0 && _lastActivityMs > 0 &&
             (millis() - _lastActivityMs > _timeoutSec * 1000UL)) {
    _lastActivityMs = millis();
    return ButtonEvent::SLEEP;
  }

  return ev;
}

#endif // PLATFORM_ESP32
