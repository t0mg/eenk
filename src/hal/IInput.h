#pragma once
#include <stdint.h>
/**
 * eenk — IInput: Platform-agnostic input interface
 *
 * Implemented by:
 *   SDLInput   (PLATFORM_NATIVE)   — keyboard & mouse mapping via SDL_PollEvent
 *   EspInput   (PLATFORM_ESP32)    — unified BoardConfig-driven InputManager (buttons + touch)
 */

/** All possible button events the game engine cares about. */
enum class ButtonEvent {
  NONE,    ///< No input this frame
  UP,      ///< Navigate up / previous choice
  DOWN,    ///< Navigate down / next choice
  LEFT,    ///< Scroll left / page back
  RIGHT,   ///< Scroll right / page forward
  CONFIRM, ///< Select / advance narrative
  BACK,    ///< Save / exit / cancel
  SLEEP,   ///< Device power off / sleep requested
  QUIT,    ///< Platform quit (window close, power button)
  SWIPE_UP,
  SWIPE_DOWN,
  SWIPE_LEFT,
  SWIPE_RIGHT,
  TOP_EDGE_SWIPE,
};

class IInput {
public:
  virtual ~IInput() = default;

  /**
   * Non-blocking poll for the next button event.
   * Returns ButtonEvent::NONE if no key/button was pressed since the last call.
   */
  virtual ButtonEvent pollInput() = 0;

  /**
   * Returns the last recorded touch coordinate (x, y) if a touch event occurred.
   * Returns false if no touch is active.
   */
  virtual bool getTouchPosition(int& x, int& y) const {
    x = -1;
    y = -1;
    return false;
  }

  /**
   * True while the physical CONFIRM button is held down, read from the
   * hardware at call time. Lets a screen tell a long press from a short one
   * after receiving CONFIRM (which fires when the button goes down). Inputs
   * that cannot tell (touch-only boards, test mocks) return false, so a long
   * press is never detected on them.
   */
  virtual bool isConfirmHeld() { return false; }

  /**
   * Returns the timestamp (in millis) of the last physical button
   * press/release.
   */
  virtual uint32_t getLastActivityTime() const = 0;

  /**
   * Set the inactivity timeout in seconds (0 = disabled).
   */
  virtual void setAutoSleepTimeout(uint16_t seconds) = 0;

  /**
   * Reset the inactivity timer to the current time.
   */
  virtual void resetActivityTimer() = 0;
};
