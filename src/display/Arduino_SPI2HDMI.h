/*
 * Sipeed SPI2HDMI: an FPGA module that behaves like an ILI9341 SPI LCD and outputs HDMI
 * (640x480@60 or 1280x720@30). It stores the picture in its own frame buffer.
 * https://wiki.sipeed.com/spi2hdmi
 */
#ifndef _ARDUINO_SPI2HDMI_H_
#define _ARDUINO_SPI2HDMI_H_

#include "../Arduino_GFX.h"
#include "../Arduino_TFT.h"

#define SPI2HDMI_RST_DELAY 20   ///< delay ms wait for reset finish
#define SPI2HDMI_MODE_DELAY 50  ///< delay ms wait for the video clock after MODESET
#define SPI2HDMI_ERASE_DELAY 32 ///< ms, two frames

#define SPI2HDMI_SWRESET 0x01
#define SPI2HDMI_INVOFF 0x20
#define SPI2HDMI_INVON 0x21
#define SPI2HDMI_DISPOFF 0x28
#define SPI2HDMI_DISPON 0x29
#define SPI2HDMI_CASET 0x2A
#define SPI2HDMI_PASET 0x2B
#define SPI2HDMI_RAMWR 0x2C
#define SPI2HDMI_MADCTL 0x36
#define SPI2HDMI_COLMOD 0x3A
#define SPI2HDMI_SCALESET 0x88 ///< pixel replication, counted from the mode's smallest zoom
#define SPI2HDMI_MODESET 0x8B  ///< 0: 640x480@60, 1: 1280x720@30
#define SPI2HDMI_ERASE 0x8C    ///< 1: blank the whole frame buffer

#define SPI2HDMI_480P60 0
#define SPI2HDMI_720P30 1

class Arduino_SPI2HDMI : public Arduino_TFT
{
public:
  /*
   * mode: SPI2HDMI_480P60 or SPI2HDMI_720P30
   * zoom: 1, 2, 4, 8 or 16 (720p: 2, 4, 8, 16). The canvas is the output size divided by the zoom,
   *       e.g. 480p zoom 2 = 320x240, 720p zoom 2 = 640x360.
   * qspi_strap: for QSPI data buses only, the GPIO wired to the module's IO3 (= D3). The module
   *       selects QSPI when IO3 is high while RST is released, so begin() drives this pin high
   *       and pulses RST before the bus takes the pin over. Needs rst. Leave undefined for SPI.
   */
  Arduino_SPI2HDMI(
      Arduino_DataBus *bus, int8_t rst = GFX_NOT_DEFINED,
      uint8_t mode = SPI2HDMI_480P60, uint8_t zoom = 2, int8_t qspi_strap = GFX_NOT_DEFINED);

  bool begin(int32_t speed = GFX_NOT_DEFINED) override;
  void writeAddrWindow(int16_t x, int16_t y, uint16_t w, uint16_t h) override;
  void writeFillRectPreclipped(int16_t x, int16_t y, int16_t w, int16_t h, uint16_t color) override;
  void setRotation(uint8_t r) override; // the module cannot rotate: always 0
  void invertDisplay(bool) override;
  void displayOn() override;
  void displayOff() override;

  // change output mode and zoom after begin(); the canvas size changes with them
  bool setVideoMode(uint8_t mode, uint8_t zoom);

protected:
  void tftInit() override;

private:
  // The module's FPGA has a 512-byte receive FIFO. Narrow writes (few bytes
  // per row) trigger a HyperRAM burst flush on every row boundary, stalling
  // the FIFO consumer for ~1-2 us per row. Meanwhile the SPI master keeps
  // pushing bytes in. The FIFO overflow silently discards data until CS
  // rises, which in a batched draw can wipe everything that follows the
  // overflow point. s2h_narrowThrottle() inserts a short delay after a
  // narrow fill so the FPGA can drain the pending flushes before new data
  // arrives.
  void s2h_narrowThrottle(int16_t w, int16_t h) const;
  static int16_t canvasW(uint8_t mode, uint8_t zoom) { return (mode ? 1280 : 640) / (zoom ? zoom : 1); }
  static int16_t canvasH(uint8_t mode, uint8_t zoom) { return (mode ? 720 : 480) / (zoom ? zoom : 1); }
  bool sendVideoMode(uint8_t mode, uint8_t zoom);

  uint8_t _mode, _zoom;
  int8_t _qspi_strap;
};

#endif
