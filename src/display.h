#pragma once
// =========================================================================
// Small TFT_eSPI-compatible wrapper around Arduino_GFX.
// The Guition JC4827W543 uses an NV3041A panel on a QSPI bus, which
// TFT_eSPI does not support. This class exposes the subset of the
// TFT_eSPI API used by this project and renders into a PSRAM framebuffer
// (Arduino_Canvas) that is pushed to the panel with flush().
// =========================================================================
#include <Arduino.h>
#include <Arduino_GFX_Library.h>

// Text datums (same meaning as TFT_eSPI)
enum : uint8_t {
  TL_DATUM = 0, TC_DATUM, TR_DATUM,
  ML_DATUM, MC_DATUM, MR_DATUM,
  BL_DATUM, BC_DATUM, BR_DATUM
};

class Display {
public:
  bool begin();
  void flush();                                // push framebuffer to the LCD
  void setBrightness(bool on);
  void sleep();                                // backlight + panel off

  int16_t width() const;
  int16_t height() const;

  uint16_t color565(uint8_t r, uint8_t g, uint8_t b) {
    return ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
  }

  // Primitives
  void fillScreen(uint16_t c);
  void fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c);
  void fillRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c);
  void drawLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c);
  void drawFastHLine(int32_t x, int32_t y, int32_t w, uint16_t c);
  void drawCircle(int32_t x, int32_t y, int32_t r, uint16_t c);
  void fillCircle(int32_t x, int32_t y, int32_t r, uint16_t c);
  void drawRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c);
  void pushImage(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t *data); // RGB565

  // Text
  void setFreeFont(const GFXfont *f) { _font = f; }
  void setTextFont(uint8_t n);                 // maps TFT_eSPI built-in fonts to free fonts
  void setTextSize(uint8_t s) { _size = s ? s : 1; }
  void setTextColor(uint16_t fg) { _fg = fg; _hasBg = false; }
  void setTextColor(uint16_t fg, uint16_t bg) { _fg = fg; _bg = bg; _hasBg = true; }
  void setTextDatum(uint8_t d) { _datum = d; }
  int16_t textWidth(const String &s);
  int16_t fontHeight();
  void drawString(const String &s, int32_t x, int32_t y);

private:
  Arduino_GFX *_canvas = nullptr;
  const GFXfont *_font = nullptr;
  uint8_t _size = 1;
  uint8_t _datum = TL_DATUM;
  uint16_t _fg = 0xFFFF, _bg = 0x0000;
  bool _hasBg = false;
};
