/*******************************************************************************
 * ESP32_JPEG Wrapper Class
 *
 * Dependent libraries:
 * ESP32_JPEG: https://github.com/esp-arduino-libs/ESP32_JPEG.git
 ******************************************************************************/
#pragma once

#if defined(ESP32)
#include <esp_jpeg_dec.h>

#define READ_BATCH_SIZE 1024

class MjpegClass
{
public:
  ~MjpegClass()
  {
    close();
  }

  bool setup(
      const char *path, uint8_t *mjpeg_buf,
      uint16_t *output_buf, size_t output_buf_size, bool useBigEndian,
      size_t mjpeg_buf_size = 0)
  {
    close();

    if ((!path) || (!mjpeg_buf) || (!output_buf) || (output_buf_size == 0))
    {
      return false;
    }

    _input = fopen(path, "rb");
    if (!_input)
    {
      return false;
    }

    _mjpeg_buf = mjpeg_buf;
    _mjpeg_buf_size = mjpeg_buf_size;
    _output_buf = (uint8_t *)output_buf;
    _output_buf_size = output_buf_size;
    _useBigEndian = useBigEndian;
    _read = 0;
    _p = _mjpeg_buf;
    _w = 0;
    _h = 0;

    return true;
  }

  bool readMjpegBuf()
  {
    if ((!_input) || (!_mjpeg_buf))
    {
      return false;
    }

    if (_read == 0)
    {
      // _mjpeg_buf empty
      _read = readBatch(_mjpeg_buf, availableCapacity());
    }
    else
    {
      // pad previous remain data to the start of _mjpeg_buf
      if ((_read < 0) || ((_mjpeg_buf_size > 0) && ((size_t)_read > _mjpeg_buf_size)))
      {
        return false;
      }
      memmove(_mjpeg_buf, _p, (size_t)_read);
    }

    bool found_FFD8 = false;
    _p = _mjpeg_buf;
    while ((_read > 0) && (!found_FFD8))
    {
      while ((_read > 1) && (!found_FFD8))
      {
        --_read;
        if ((*_p++ == 0xFF) && (*_p == 0xD8)) // JPEG header
        {
          // Serial.printf("Found FFD8 at: %d.\n", i);
          found_FFD8 = true;
        }
      }
      if (!found_FFD8)
      {
        if (*_p == 0xFF)
        {
          _mjpeg_buf[0] = 0xFF;
          size_t remaining = availableCapacity(1);
          _read = readBatch(_mjpeg_buf + 1, remaining) + 1;
        }
        else
        {
          _read = readBatch(_mjpeg_buf, READ_BATCH_SIZE);
        }
        _p = _mjpeg_buf;
      }
    }

    if (!found_FFD8)
    {
      return false;
    }

    // rewind 1 byte
    --_p;
    ++_read;

    // pad JPEG header to the start of _mjpeg_buf
    if (_p > _mjpeg_buf)
    {
      size_t offset = (size_t)(_p - _mjpeg_buf);
      size_t remaining = availableCapacity();
      if (((size_t)_read > remaining) || ((_mjpeg_buf_size > 0) && (offset + (size_t)_read > _mjpeg_buf_size)))
      {
        return false;
      }
      memmove(_mjpeg_buf, _p, (size_t)_read);
    }

    // skip JPEG header
    _p += 2;
    _read -= 2;

    if (_read == 0)
    {
      size_t offset = (size_t)(_p - _mjpeg_buf);
      _read = readBatch(_p, availableCapacity(offset));
    }

    bool found_FFD9 = false;
    while ((_read > 0) && (!found_FFD9))
    {
      while ((_read > 1) && (!found_FFD9))
      {
        --_read;
        if ((*_p++ == 0xFF) && (*_p == 0xD9)) // JPEG trailer
        {
          // Serial.printf("Found FFD9 at: %d.\n", i);
          found_FFD9 = true;
        }
      }

      if (!found_FFD9)
      {
        size_t append_offset = (size_t)(_p - _mjpeg_buf) + (size_t)_read;
        size_t remaining = availableCapacity(append_offset);
        if (remaining == 0)
        {
          return false;
        }
        size_t appended = readBatch(_p + _read, remaining);
        if (appended == 0)
        {
          return false;
        }
        _read += appended;
        // Serial.printf("_read: %d\n", _read - 1);
      }
    }

    if (found_FFD9)
    {
      ++_p;
      --_read;
      return true;
    }

    return false;
  }

  bool decodeJpg()
  {
    jpeg_dec_config_t cfg = DEFAULT_JPEG_DEC_CONFIG();
    cfg.output_type = _useBigEndian
                          ? JPEG_PIXEL_FORMAT_RGB565_BE
                          : JPEG_PIXEL_FORMAT_RGB565_LE;

    jpeg_dec_handle_t dec = NULL;
    if (jpeg_dec_open(&cfg, &dec) != JPEG_ERR_OK) {
      Serial.println("jpeg_dec_open failed");
      return false;
    }

    jpeg_dec_io_t io = {};
    jpeg_dec_header_info_t info = {};
    io.inbuf = (uint8_t *)_mjpeg_buf;
    io.inbuf_len = _p - _mjpeg_buf;

    jpeg_error_t err = jpeg_dec_parse_header(dec, &io, &info);
    if (err == JPEG_ERR_OK) {
      // Serial.printf("header: %u x %u\n", info.width, info.height);
      size_t pixel_bytes = (size_t)info.width * (size_t)info.height * 2;
      if ((info.width == 0) || (info.height == 0) || (pixel_bytes > _output_buf_size))
      {
        jpeg_dec_close(dec);
        return false;
      }
      io.outbuf = _output_buf;
      err = jpeg_dec_process(dec, &io);
      if (err == JPEG_ERR_OK) {
        _w = info.width;
        _h = info.height;
      } else {
        Serial.printf("jpeg_dec_process failed: %d\n", (int)err);
        jpeg_dec_close(dec);
        return false;
      }
    } else {
      Serial.printf("jpeg_dec_parse_header failed: %d\n", (int)err);
      jpeg_dec_close(dec);
      return false;
    }
    jpeg_dec_close(dec);

    return true;
  }

  int16_t getWidth()
  {
    return _w;
  }

  int16_t getHeight()
  {
    return _h;
  }

  void close()
  {
    if (_input)
    {
      fclose(_input);
      _input = NULL;
    }
  }

private:
  FILE *_input = NULL;
  uint8_t *_mjpeg_buf = NULL;
  uint8_t *_output_buf = NULL;
  size_t _output_buf_size = 0;
  size_t _mjpeg_buf_size = 0;
  bool _useBigEndian = true;

  int16_t _w = 0, _h = 0;

  uint8_t *_p = NULL;
  int32_t _read = 0;

  size_t availableCapacity(size_t offset = 0) const
  {
    if (_mjpeg_buf_size == 0)
    {
      return READ_BATCH_SIZE;
    }
    if (offset >= _mjpeg_buf_size)
    {
      return 0;
    }
    size_t remaining = _mjpeg_buf_size - offset;
    return (remaining < READ_BATCH_SIZE) ? remaining : READ_BATCH_SIZE;
  }

  size_t readBatch(uint8_t *destination, size_t requested)
  {
    if ((!_input) || (!destination) || (requested == 0))
    {
      return 0;
    }
    if (requested > READ_BATCH_SIZE)
    {
      requested = READ_BATCH_SIZE;
    }
    return fread(destination, 1, requested, _input);
  }
};

#endif // defined(ESP32)
