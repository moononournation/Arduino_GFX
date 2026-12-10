#include "Arduino_SPI2HDMI.h"
#include "SPI.h"

Arduino_SPI2HDMI::Arduino_SPI2HDMI(
    Arduino_DataBus *bus, int8_t rst, uint8_t mode, uint8_t zoom, int8_t qspi_strap)
    : Arduino_TFT(bus, rst, 0, false, canvasW(mode, zoom), canvasH(mode, zoom), 0, 0, 0, 0),
      _mode(mode), _zoom(zoom), _qspi_strap(qspi_strap)
{
}

bool Arduino_SPI2HDMI::begin(int32_t speed)
{
  _override_datamode = SPI_MODE0; // always use SPI_MODE0

  // The transport (SPI or QSPI) is latched from IO3 when RST is released, so the hardware reset
  // has to happen before the data bus claims its pins.
  if (_rst != GFX_NOT_DEFINED)
  {
    if (_qspi_strap != GFX_NOT_DEFINED)
    {
      pinMode(_qspi_strap, OUTPUT);
      digitalWrite(_qspi_strap, HIGH);
    }
    pinMode(_rst, OUTPUT);
    digitalWrite(_rst, LOW);
    delay(SPI2HDMI_RST_DELAY);
    digitalWrite(_rst, HIGH);
    delay(SPI2HDMI_RST_DELAY);
  }

  return Arduino_TFT::begin(speed);
}

void Arduino_SPI2HDMI::setRotation(uint8_t)
{
  Arduino_TFT::setRotation(0); // rotation and mirroring are not available
}

void Arduino_SPI2HDMI::writeAddrWindow(int16_t x, int16_t y, uint16_t w, uint16_t h)
{
  if ((x != _currentX) || (w != _currentW))
  {
    _currentX = x;
    _currentW = w;
    _bus->writeC8D16D16Split(SPI2HDMI_CASET, x, x + w - 1);
  }

  if ((y != _currentY) || (h != _currentH))
  {
    _currentY = y;
    _currentH = h;
    _bus->writeC8D16D16Split(SPI2HDMI_PASET, y, y + h - 1);
  }

  _bus->writeCommand(SPI2HDMI_RAMWR); // write to RAM
}

void Arduino_SPI2HDMI::invertDisplay(bool i)
{
  _bus->sendCommand(i ? SPI2HDMI_INVON : SPI2HDMI_INVOFF);
}

void Arduino_SPI2HDMI::displayOn(void)
{
  _bus->sendCommand(SPI2HDMI_DISPON);
}

void Arduino_SPI2HDMI::displayOff(void)
{
  _bus->sendCommand(SPI2HDMI_DISPOFF);
}

bool Arduino_SPI2HDMI::sendVideoMode(uint8_t mode, uint8_t zoom)
{
  uint8_t shift = 0;
  while ((shift < 5) && ((1 << shift) != zoom))
  {
    shift++;
  }
  if ((mode > SPI2HDMI_720P30) || (shift > 4) || (mode && (shift == 0)))
  {
    return false; // 720p starts at zoom 2
  }

  _bus->beginWrite();
  _bus->writeC8D8(SPI2HDMI_MODESET, mode);
  _bus->endWrite();
  delay(SPI2HDMI_MODE_DELAY);
  _bus->beginWrite();
  _bus->writeC8D8(SPI2HDMI_SCALESET, mode ? (shift - 1) : shift);
  _bus->writeC8D8(SPI2HDMI_ERASE, 1); // blank the frame buffer: the old picture would show at the new zoom
  _bus->endWrite();
  delay(SPI2HDMI_ERASE_DELAY);
  return true;
}

bool Arduino_SPI2HDMI::setVideoMode(uint8_t mode, uint8_t zoom)
{
  if (!sendVideoMode(mode, zoom))
  {
    return false;
  }
  _mode = mode;
  _zoom = zoom;
  WIDTH = canvasW(mode, zoom);
  HEIGHT = canvasH(mode, zoom);
  Arduino_TFT::setRotation(0); // refresh _width, _height and the cached window
  return true;
}

// --- FIFO-overflow throttle for narrow writes ---
//
// The product FPGA (GW1NSR-4C) has a 512-byte SPI receive FIFO.  For a
// narrow window (< 32 pixels wide) every row lands in a different 128-byte
// HyperRAM block, triggering a burst flush that stalls the FIFO consumer
// for 1-8 us.  The SPI master sends faster than the FPGA drains, so the
// FIFO level climbs during a tall narrow fill.  Within one CS transaction
// (startWrite / endWrite), overflow sets a hardware discard flag that drops
// ALL remaining bytes until CS rises.
//
// Fix: break narrow fills into chunks of S2H_CHUNK_ROWS rows.  Each chunk
// is small enough that the FIFO never overflows (even at the minimum FPGA
// drain rate).  A short delay between chunks lets the FPGA catch up.
// Wide fills (>= 32 px per row) are sent in one shot -- the per-row data
// is large enough that the SPI byte time alone gives the FPGA time to
// drain.

// Maximum rows per chunk for narrow fills.  Chosen so that the total chunk
// data (CHUNK_ROWS * row_bytes) stays well under 512.  At 2 bytes/row
// (1 px wide RGB565) this is 256 bytes, leaving headroom for command bytes
// and FIFO that hasn't fully drained from a previous operation.
static constexpr int16_t S2H_CHUNK_ROWS = 128;

// Per-row drain delay in microseconds.  Measured minimum flush time is
// 1.2 us (no scanout contention); worst observed is ~8 us (concurrent
// line fetch).  3 us covers the common case; the FIFO headroom absorbs
// occasional longer flushes.
static constexpr uint32_t S2H_FLUSH_US = 3;

void Arduino_SPI2HDMI::s2h_narrowThrottle(int16_t w, int16_t h) const
{
  uint32_t row_bytes = (uint32_t)w * 2;
  if (row_bytes >= 64 || h <= 1)
  {
    return;
  }
  uint32_t drain_us = (uint32_t)h * S2H_FLUSH_US;
  uint32_t spi_us   = (row_bytes * (uint32_t)h) / 4;
  if (drain_us > spi_us)
  {
    delayMicroseconds(drain_us - spi_us);
  }
}

void Arduino_SPI2HDMI::writeFillRectPreclipped(
    int16_t x, int16_t y,
    int16_t w, int16_t h, uint16_t color)
{
#ifdef ESP8266
  yield();
#endif
  writeAddrWindow(x, y, w, h);

  uint32_t row_bytes = (uint32_t)w * 2;
  if (row_bytes < 64 && h > S2H_CHUNK_ROWS)
  {
    // Send narrow fill in chunks so the FIFO never overflows.
    // The address window was already set; writeRepeat continues
    // the RAMWR pixel stream without a new command.
    int16_t remaining = h;
    while (remaining > 0)
    {
      int16_t chunk = (remaining > S2H_CHUNK_ROWS) ? S2H_CHUNK_ROWS : remaining;
      writeRepeat(color, (uint32_t)chunk * w);
      remaining -= chunk;
      if (remaining > 0)
      {
        s2h_narrowThrottle(w, chunk);
      }
    }
    // Final drain: let the last chunk's flushes complete before the
    // caller sends more data in the same CS batch.
    s2h_narrowThrottle(w, h > S2H_CHUNK_ROWS ? S2H_CHUNK_ROWS : h);
  }
  else
  {
    writeRepeat(color, (uint32_t)w * h);
    // Post-write throttle for short narrow fills (h <= CHUNK_ROWS but
    // still narrow enough to accumulate some FIFO debt).
    s2h_narrowThrottle(w, h);
  }
}

void Arduino_SPI2HDMI::tftInit()
{
  // hardware reset was done in begin(); a software reset restores the defaults without
  // touching the SPI/QSPI selection
  _bus->sendCommand(SPI2HDMI_SWRESET);
  delay(SPI2HDMI_RST_DELAY);

  if (!sendVideoMode(_mode, _zoom))
  {
    _mode = SPI2HDMI_480P60; // invalid combination: fall back to 320x240
    _zoom = 2;
    sendVideoMode(_mode, _zoom);
    WIDTH = canvasW(_mode, _zoom);
    HEIGHT = canvasH(_mode, _zoom);
  }

  _bus->beginWrite();
  _bus->writeC8D8(SPI2HDMI_COLMOD, 0x55); // RGB565
  _bus->writeC8D8(SPI2HDMI_MADCTL, 0x00); // RGB order
  _bus->endWrite();
  _bus->sendCommand(SPI2HDMI_DISPON);
}
