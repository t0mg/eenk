#ifdef PLATFORM_ESP32

#include "EspEinkDisplay.h"
#include <Arduino.h>
#include <BoardConfig.h>
#include <SPI.h>

#if FREEINK_DEVICE_X4PRO || FREEINK_DEVICE_X4CLASSIC
#include <XteinkDetect.h>
#endif

EspEinkDisplay::EspEinkDisplay()
    : _eink(BoardConfig::ACTIVE.display.sclk,
            BoardConfig::ACTIVE.display.mosi,
            BoardConfig::ACTIVE.display.cs,
            BoardConfig::ACTIVE.display.dc,
            BoardConfig::ACTIVE.display.rst,
            BoardConfig::ACTIVE.display.busy),
      _gfxRenderer(_eink) {
  // Ensure any switched SD rail on a shared SPI bus is powered & deselected
  // before the panel drives SCLK/MOSI.
  BoardConfig::releaseSdRail();

#if FREEINK_DEVICE_X3
  if (BoardConfig::ACTIVE.board == BoardConfig::Board::XteinkX3 ||
      BoardConfig::ACTIVE.board == BoardConfig::Board::XteinkX3Uc8279) {
    _eink.setDisplayX3();
  }
#endif

#if FREEINK_DEVICE_X4PRO || FREEINK_DEVICE_X4CLASSIC
  // Auto-detect X4 Pro / X4 Classic controller variant (SSD1677 vs UC8179 vs UC8279)
  if (freeink::applyXteinkDisplayController()) {
    Serial.println("[Display] Display controller promoted via XteinkDetect.");
  } else {
    Serial.println("[Display] Display controller kept default profile choice.");
  }
#endif

  _eink.begin();

  // On boards where SPI SD shares the display SPI bus, ensure MISO is attached
  // to the SPI controller so SD.begin() can read without reinitializing the bus.
  // The panel driver has usually started the bus already (SSD1677 passes no
  // MISO), and SPIClass::begin() is a no-op once the bus is running, so attach
  // the pin to the live bus directly.
  const auto &d = BoardConfig::ACTIVE.display;
  const auto &sd = BoardConfig::ACTIVE.sd;
  if (BoardConfig::ACTIVE.sdmmc.busWidth == 0 && !sd.separateSpi &&
      sd.miso >= 0) {
    if (SPI.bus()) {
      if (!spiAttachMISO(SPI.bus(), sd.miso)) {
        Serial.printf("[Display] Failed to attach SD MISO (GPIO%d) to SPI bus\n",
                      sd.miso);
      }
    } else {
      SPI.begin(d.sclk, sd.miso, d.mosi, d.cs);
    }
  }

  _gfxRenderer.begin();
  _gfxRenderer.setOrientation(GfxRenderer::Portrait);
  clear();
}

void EspEinkDisplay::clear() {
  _gfxRenderer.clearScreen();
}

void EspEinkDisplay::present() {
  _eink.displayBuffer(EInkDisplay::FAST_REFRESH);
}

void EspEinkDisplay::fullRefresh() {
  _eink.displayBuffer(EInkDisplay::FULL_REFRESH);
}

#endif // PLATFORM_ESP32
