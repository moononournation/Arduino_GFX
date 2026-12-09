/*******************************************************************************
 * Sipeed SPI2HDMI example
 *
 * SPI2HDMI is a small FPGA module that behaves like an ILI9341 SPI LCD and outputs
 * 640x480@60 or 1280x720@30 over HDMI: https://wiki.sipeed.com/spi2hdmi
 * Signals are 3.3 V.
 *
 * 4-wire SPI wiring:  SCK -> SCK, MOSI -> IO0, DC -> IO1, CS -> CS, (RST -> RST)
 *                     leave IO2, IO3 and TE unconnected
 * QSPI wiring (ESP32): SCK -> SCK, CS -> CS, D0..D3 -> IO0..IO3, RST -> RST
 ******************************************************************************/
#include <Arduino_GFX_Library.h>

// #define USE_QSPI // ESP32 family only

#if defined(USE_QSPI)
#define PIN_CS 10
#define PIN_SCK 12
#define PIN_D0 11
#define PIN_D1 13
#define PIN_D2 14
#define PIN_D3 9
#define PIN_RST 8
Arduino_DataBus *bus = new Arduino_ESP32QSPI(PIN_CS, PIN_SCK, PIN_D0, PIN_D1, PIN_D2, PIN_D3);
// 640x480 output, zoom 2 = 320x240 canvas; PIN_D3 is passed again as the QSPI mode strap
Arduino_SPI2HDMI *gfx = new Arduino_SPI2HDMI(bus, PIN_RST, SPI2HDMI_480P60, 2, PIN_D3);
#else
// 4-wire SPI: explicit pin assignment.
// ESP32 family: use the same data pins as QSPI minus D2/D3.
//   MOSI = IO0 (PIN_D0), DC = IO1 (PIN_D1), SCK and CS as above.
// Other boards: adjust the four pin numbers for your wiring.
#if defined(ESP32)
#define PIN_SPI_CS  10
#define PIN_SPI_SCK 12
#define PIN_SPI_MOSI 11 // IO0
#define PIN_SPI_DC   13 // IO1
#define PIN_SPI_RST  8
Arduino_DataBus *bus = new Arduino_ESP32SPI(PIN_SPI_DC, PIN_SPI_CS, PIN_SPI_SCK, PIN_SPI_MOSI, -1 /*MISO*/);
Arduino_SPI2HDMI *gfx = new Arduino_SPI2HDMI(bus, PIN_SPI_RST, SPI2HDMI_480P60, 2);
#else
Arduino_DataBus *bus = create_default_Arduino_DataBus();
Arduino_SPI2HDMI *gfx = new Arduino_SPI2HDMI(bus, GFX_NOT_DEFINED, SPI2HDMI_480P60, 2);
#endif
#endif

void setup(void)
{
  Serial.begin(115200);
  Serial.println("Arduino_GFX SPI2HDMI example");

  if (!gfx->begin(40000000)) // tested at 40 MHz (SPI and QSPI) on short wiring
  {
    Serial.println("gfx->begin() failed!");
  }
  gfx->fillScreen(RGB565_BLACK);
  gfx->drawRect(0, 0, gfx->width(), gfx->height(), RGB565_GREEN);
  gfx->setTextColor(RGB565_WHITE);
  gfx->setTextSize(3);
  gfx->setCursor(20, 20);
  gfx->println("Hello HDMI!");
}

void loop()
{
  // step through the canvas sizes: the smaller the canvas, the fewer bytes per frame
  static const uint8_t modes[][2] = {
      {SPI2HDMI_480P60, 1}, {SPI2HDMI_480P60, 2}, {SPI2HDMI_480P60, 4}, {SPI2HDMI_720P30, 2}, {SPI2HDMI_720P30, 4}};
  static uint8_t i = 1;

  delay(4000);
  i = (i + 1) % 5;
  gfx->setVideoMode(modes[i][0], modes[i][1]);
  gfx->fillScreen(RGB565_BLACK);
  gfx->drawRect(0, 0, gfx->width(), gfx->height(), RGB565_GREEN);
  for (int16_t n = 0; n < 6; n++)
  {
    gfx->fillCircle(gfx->width() / 7 * (n + 1), gfx->height() * 2 / 3, gfx->height() / 10, gfx->color565(40 * n, 255 - 40 * n, 160));
  }
  gfx->setTextSize(gfx->width() >= 320 ? 2 : 1);
  gfx->setCursor(8, 8);
  gfx->print(modes[i][0] ? "1280x720 /" : "640x480 /");
  gfx->print(modes[i][1]);
  gfx->print(" = ");
  gfx->print(gfx->width());
  gfx->print("x");
  gfx->println(gfx->height());
}
