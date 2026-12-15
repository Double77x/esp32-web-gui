#include "display.h"
#include "config.h"

static_assert(SCREEN_HEIGHT % 8 == 0, "flush() works by bands of 8 lines");

// Font data is compiled once, here. Free_Fonts.h declares the fonts
// `extern` first so they get external linkage and can be used elsewhere.
#include "Free_Fonts.h"
#include "fonts/FreeSans9pt7b.h"
#include "fonts/FreeSans12pt7b.h"
#include "fonts/FreeSansBold9pt7b.h"
#include "fonts/FreeSansBold12pt7b.h"
#include "fonts/FreeSansBold18pt7b.h"
#include "fonts/FreeSansBold24pt7b.h"

static Arduino_DataBus *s_bus = nullptr;
static Arduino_GFX *s_panel = nullptr;

bool Display::begin() {
  s_bus = new Arduino_ESP32QSPI(LCD_QSPI_CS, LCD_QSPI_SCK,
                                LCD_QSPI_D0, LCD_QSPI_D1, LCD_QSPI_D2, LCD_QSPI_D3);
  s_panel = new Arduino_NV3041A(s_bus, GFX_NOT_DEFINED /* RST */, 0 /* rotation */, true /* IPS */);

  // Full-screen framebuffer (480*272*2 = 255 KB, lands in PSRAM)
  _canvas = new Arduino_Canvas(SCREEN_WIDTH, SCREEN_HEIGHT, s_panel);
  if (!_canvas->begin()) {
    Serial.println("Display: canvas allocation failed, drawing directly to the panel");
    delete _canvas;
    _canvas = s_panel;
    if (!_canvas->begin()) return false;
  }
  _canvas->setTextWrap(false);
  _canvas->fillScreen(0x0000);
  flush();

  pinMode(LCD_BACKLIGHT, OUTPUT);
  setBrightness(true);
  return true;
}

// Send only what changed: the frame is compared, by bands of 8 lines, with a
// copy of what the LCD already shows.
void Display::flush() {
  if (!_canvas || _canvas == s_panel) return; // direct drawing: nothing to push
  static uint16_t *shown = nullptr;
  static bool shownValid = false;
  const int BAND = 8;
  uint16_t *fb = static_cast<Arduino_Canvas *>(_canvas)->getFramebuffer();
  if (!shown) shown = (uint16_t *)ps_malloc(SCREEN_WIDTH * SCREEN_HEIGHT * 2);
  if (!shown || !fb) { _canvas->flush(); return; }

  int start = -1; // first line of the current run of modified bands
  for (int y = 0; y <= SCREEN_HEIGHT; y += BAND) {
    bool dirty = false;
    if (y < SCREEN_HEIGHT) {
      const size_t off = y * SCREEN_WIDTH, bytes = SCREEN_WIDTH * BAND * 2;
      dirty = !shownValid || memcmp(fb + off, shown + off, bytes) != 0;
      if (dirty) memcpy(shown + off, fb + off, bytes);
    }
    if (dirty && start < 0) start = y;
    if (!dirty && start >= 0) {
      s_panel->draw16bitRGBBitmap(0, start, fb + start * SCREEN_WIDTH, SCREEN_WIDTH, y - start);
      start = -1;
    }
  }
  shownValid = true;
}
void Display::setBrightness(bool on) { digitalWrite(LCD_BACKLIGHT, on ? HIGH : LOW); }
void Display::sleep() {
  setBrightness(false);
  if (s_panel) s_panel->displayOff();
}
int16_t Display::width() const { return SCREEN_WIDTH; }
int16_t Display::height() const { return SCREEN_HEIGHT; }

void Display::fillScreen(uint16_t c) { _canvas->fillScreen(c); }
void Display::fillRect(int32_t x, int32_t y, int32_t w, int32_t h, uint16_t c) { _canvas->fillRect(x, y, w, h, c); }
void Display::fillRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c) { _canvas->fillRoundRect(x, y, w, h, r, c); }
void Display::drawLine(int32_t x0, int32_t y0, int32_t x1, int32_t y1, uint16_t c) { _canvas->drawLine(x0, y0, x1, y1, c); }
void Display::drawFastHLine(int32_t x, int32_t y, int32_t w, uint16_t c) { _canvas->drawFastHLine(x, y, w, c); }
void Display::drawCircle(int32_t x, int32_t y, int32_t r, uint16_t c) { _canvas->drawCircle(x, y, r, c); }
void Display::fillCircle(int32_t x, int32_t y, int32_t r, uint16_t c) { _canvas->fillCircle(x, y, r, c); }

void Display::drawRoundRect(int32_t x, int32_t y, int32_t w, int32_t h, int32_t r, uint16_t c) { _canvas->drawRoundRect(x, y, w, h, r, c); }
void Display::pushImage(int32_t x, int32_t y, int32_t w, int32_t h, const uint16_t *data) {
  _canvas->draw16bitRGBBitmap(x, y, (uint16_t *)data, w, h);
}

void Display::setTextFont(uint8_t n) {
  // TFT_eSPI built-in fonts are not available: approximate them.
  switch (n) {
    case 1:
    case 2:  _font = &FreeSans9pt7b; break;
    case 4:  _font = &FreeSans12pt7b; break;
    default: _font = &FreeSansBold24pt7b; break;
  }
}

// --- Font metrics helpers ---
static const GFXglyph *glyphOf(const GFXfont *f, char c) {
  if (!f || (uint8_t)c < f->first || (uint8_t)c > f->last) return nullptr;
  return &f->glyph[(uint8_t)c - f->first];
}

static int16_t capHeight(const GFXfont *f) {
  const GFXglyph *g = glyphOf(f, 'A');
  return g ? -g->yOffset : 8;
}

static int16_t descent(const GFXfont *f) {
  const GFXglyph *g = glyphOf(f, 'g');
  return g ? (g->height + g->yOffset) : 0;
}

int16_t Display::textWidth(const String &s) {
  if (!_font) return s.length() * 6 * _size;
  int32_t w = 0;
  for (size_t i = 0; i < s.length(); i++) {
    const GFXglyph *g = glyphOf(_font, s[i]);
    if (g) w += g->xAdvance;
  }
  return w * _size;
}

int16_t Display::fontHeight() {
  return _font ? _font->yAdvance * _size : 8 * _size;
}

void Display::drawString(const String &s, int32_t x, int32_t y) {
  _canvas->setFont(_font);
  _canvas->setTextSize(_size);

  const int16_t w = textWidth(s);
  const int16_t cap = _font ? capHeight(_font) * _size : 8 * _size;
  const int16_t desc = _font ? descent(_font) * _size : 0;

  // Horizontal alignment
  switch (_datum % 3) {
    case 1: x -= w / 2; break; // centre
    case 2: x -= w; break;     // right
  }

  // Vertical alignment -> baseline position
  int32_t baseline;
  switch (_datum / 3) {
    case 0:  baseline = y + cap; break;      // top
    case 1:  baseline = y + cap / 2; break;  // middle
    default: baseline = y - desc; break;     // bottom
  }

  if (_hasBg && _bg != _fg) {
    _canvas->fillRect(x - 1, baseline - cap - 2, w + 2, cap + desc + 4, _bg);
  }

  _canvas->setTextColor(_fg);
  if (_font) {
    _canvas->setCursor(x, baseline);
  } else {
    _canvas->setCursor(x, baseline - cap); // classic font: cursor is top-left
  }
  _canvas->print(s);
}
