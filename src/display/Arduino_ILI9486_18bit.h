#pragma once

#include "Arduino_ILI9486.h"
#include "../Arduino_TFT_18bit.h"

static const uint8_t ili9486_18bit_init_operations[] = {
    BEGIN_WRITE,
    //  Power control settings
    WRITE_C8_D16, 0xC0, 0x19, 0x1a,
    WRITE_C8_D16, 0xC1, 0x45, 0x00,
    WRITE_C8_D8, 0xC2, 0x33, //  Power/Reset on default

    WRITE_C8_D16, 0xC5, 0x00, 0x28, //  VCOM control

    WRITE_C8_D16, 0xB1, 0xA0, 0x11, //  Frame rate control

    WRITE_C8_D8, 0xB4, 0x02, //  Display Z Inversion

    WRITE_COMMAND_8, ILI9486_GMCTRP1, //  Positive Gamma control
    WRITE_BYTES, 15,
    0x1F, 0x25, 0x22, 0x0B,
    0x06, 0x0A, 0x4E, 0xC6,
    0x39, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00,

    WRITE_COMMAND_8, ILI9486_GMCTRN1, //  Negative Gamma control
    WRITE_BYTES, 15,
    0x1F, 0x3F, 0x3F, 0x0F,
    0x1F, 0x0F, 0x46, 0x49,
    0x31, 0x05, 0x09, 0x03,
    0x1C, 0x1A, 0x00,

    WRITE_C8_D8, ILI9486_PIXFMT, 0x66, // 18 bit colour interface

    WRITE_COMMAND_8, ILI9486_SLPOUT, // Sleep out

    END_WRITE,

    DELAY, ILI9486_SLPOUT_DELAY,

    BEGIN_WRITE,
    WRITE_COMMAND_8, ILI9486_DISPON,
    END_WRITE};

class Arduino_ILI9486_18bit : public Arduino_TFT_18bit
{
public:
  Arduino_ILI9486_18bit(Arduino_DataBus *bus, int8_t rst = GFX_NOT_DEFINED, uint8_t r = 0, bool ips = false);

  bool begin(int32_t speed = GFX_NOT_DEFINED) override;

  void setRotation(uint8_t r) override;

  void writeAddrWindow(int16_t x, int16_t y, uint16_t w, uint16_t h) override;

  void invertDisplay(bool) override;
  void displayOn() override;
  void displayOff() override;

protected:
  void tftInit() override;

private:
};
