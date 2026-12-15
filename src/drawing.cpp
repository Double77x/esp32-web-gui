#include "drawing.h"
#include "config.h"     // For screen dimensions, fonts
#include "globals.h"    // For tft, colors, currentSsid
#include "Free_Fonts.h"
#include <WiFi.h>
#include <time.h>       // For WiFi.localIP()

// =====================================================
// --- COLOR DEFINITIONS ---
// These create the actual variables in memory.
// =====================================================
uint16_t CAT_BG;
uint16_t CAT_TEXT;
uint16_t CAT_MUTED;
uint16_t CAT_ACCENT;
uint16_t CAT_SURFACE;
uint16_t CAT_GREEN;
uint16_t CAT_RED;

// New Colors for Weather/Stocks
uint16_t CAT_YELLOW;
uint16_t CAT_BLUE;
uint16_t CAT_WHITE;
uint16_t CAT_GREY;

// =====================================================
// --- INTERNAL HELPER ---
// Converts 24-bit hex (HTML style) to 16-bit 565 (TFT style)
// =====================================================
uint16_t color_from_hex(uint32_t hex) {
  uint8_t r = (hex >> 16) & 0xFF;
  uint8_t g = (hex >> 8) & 0xFF;
  uint8_t b = hex & 0xFF;
  return tft.color565(r, g, b);
}

// =====================================================
// --- INITIALIZE COLORS ---
// Call this in setup() before drawing anything!
// Using "Catppuccin Mocha" palette for modern look
// =====================================================
void init_colors() {
  // Base UI
  CAT_BG      = color_from_hex(0x1E1E2E); // Base
  CAT_TEXT    = color_from_hex(0xCDD6F4); // Text
  CAT_MUTED   = color_from_hex(0x6C7086); // Overlay0
  CAT_ACCENT  = color_from_hex(0xCBA6F7); // Mauve
  CAT_SURFACE = color_from_hex(0x181825); // Mantle (Darker header)

  // Functional Colors
  CAT_GREEN   = color_from_hex(0xA6E3A1); // Green
  CAT_RED     = color_from_hex(0xF38BA8); // Red
  
  // New Colors for Weather/Stocks
  CAT_YELLOW  = color_from_hex(0xF9E2AF); // Yellow
  CAT_BLUE    = color_from_hex(0x89B4FA); // Blue
  CAT_WHITE   = color_from_hex(0xFFFFFF); // Pure White
  CAT_GREY    = color_from_hex(0x9399B2); // Overlay1 (Lighter than muted)
}

// =====================================================
// --- DRAWING FUNCTIONS ---
// =====================================================

// Draws the top header bar with title and network status
void drawHeader(String title) {
  tft.fillRect(0, 0, SCREEN_WIDTH, HEADER_H, CAT_SURFACE);
  tft.drawLine(0, HEADER_H, SCREEN_WIDTH, HEADER_H, CAT_ACCENT);

  tft.setTextColor(CAT_TEXT, CAT_SURFACE);
#if USE_FREE_FONTS
  tft.setFreeFont(FSS9);
  tft.setTextSize(1);
#else
  tft.setTextFont(1);
  tft.setTextSize(2);
#endif

  drawLockIcon();
  tft.setTextColor(CAT_TEXT);
  tft.setTextDatum(ML_DATUM);
  tft.drawString(title, LOCK_ICON_W + 4, HEADER_H / 2);

  // Draw Network Info on the right
  tft.setTextColor(CAT_MUTED, CAT_SURFACE);
  tft.setTextDatum(MR_DATUM);
  String networkInfo = (WiFi.status() == WL_CONNECTED) ? WiFi.localIP().toString() : String("No WiFi");
  tft.drawString(networkInfo, SCREEN_WIDTH - 8, HEADER_H / 2);
}

// Draws the bottom footer bar with page toggle hint
static String footerItem(Page page) {
  return (page == PAGE_STOCKS) ? "stock" : (page == PAGE_WEATHER) ? "city" : "page";
}

// Chip usage: small chip icon + %, right of the "< prev" label
void drawCpuUsage(Page page) {
  if (cpuUsage < 0) return;
  const int y = SCREEN_HEIGHT - (FOOTER_H / 2);
  tft.setFreeFont(FSS9);
  tft.setTextSize(1);
  const int x = 10 + tft.textWidth("< prev " + footerItem(page)) + 10;
  const uint16_t c = (cpuUsage < 60) ? CAT_GREEN : (cpuUsage < 85) ? CAT_YELLOW : CAT_RED;

  tft.fillRect(x - 2, SCREEN_HEIGHT - FOOTER_H + 2, 20 + tft.textWidth("100%"), FOOTER_H - 2, CAT_SURFACE);
  for (int i = -3; i <= 3; i += 3) { // pins
    tft.drawFastHLine(x, y + i, 12, c);
    tft.drawLine(x + 6 + i, y - 6, x + 6 + i, y + 6, c);
  }
  tft.fillRect(x + 2, y - 4, 9, 9, c);
  tft.fillRect(x + 5, y - 1, 3, 3, CAT_SURFACE);

  tft.setTextColor(c);
  tft.setTextDatum(ML_DATUM);
  tft.drawString(String(cpuUsage) + "%", x + 16, y);
}

void drawFooter(Page page) {
  tft.fillRect(0, SCREEN_HEIGHT - FOOTER_H, SCREEN_WIDTH, FOOTER_H, CAT_SURFACE);
  tft.drawLine(0, SCREEN_HEIGHT - FOOTER_H, SCREEN_WIDTH, SCREEN_HEIGHT - FOOTER_H, CAT_ACCENT);

  tft.setFreeFont(FSS9);
  tft.setTextSize(1);
  const int y = SCREEN_HEIGHT - (FOOTER_H / 2);

  // Touch zones: left third = previous, middle = next page, right third = next
  const char *nextPage = (page == PAGE_STOCKS) ? "Weather" : (page == PAGE_WEATHER) ? "Overview" : "Stocks";
  const String item = footerItem(page);

  tft.setTextColor(CAT_MUTED);
  tft.setTextDatum(ML_DATUM);
  String prevText = String("< prev ") + item;
  tft.drawString(prevText, 10, y);
  drawCpuUsage(page);
  tft.setTextColor(CAT_MUTED);
  tft.setTextDatum(MR_DATUM);
  tft.drawString(String("next ") + item + " >", SCREEN_WIDTH - 10, y);

  tft.setTextColor(CAT_TEXT);
  tft.setTextDatum(MC_DATUM);
  tft.drawString(String("tap: ") + nextPage, SCREEN_WIDTH / 2, y);
}

// Redraws just the network info part of the header after a reconnect
void updateHeaderIP() {
  // Clear the right side of the header
  tft.fillRect(SCREEN_WIDTH / 2, 0, SCREEN_WIDTH / 2, HEADER_H, CAT_SURFACE);
  tft.drawLine(0, HEADER_H, SCREEN_WIDTH, HEADER_H, CAT_ACCENT); // Redraw line segment

  tft.setTextColor(CAT_MUTED, CAT_SURFACE);
#if USE_FREE_FONTS
  tft.setFreeFont(FSS9);
  tft.setTextSize(1);
#else
  tft.setTextFont(1);
  tft.setTextSize(2);
#endif
  tft.setTextDatum(MR_DATUM);
  String networkInfo = (WiFi.status() == WL_CONNECTED) ? WiFi.localIP().toString() : String("No WiFi");
  tft.drawString(networkInfo, SCREEN_WIDTH - 8, HEADER_H / 2);
  tft.flush();
}

// Draws a large status message in the center of the screen
void drawStatusMessage(const String& msg, uint16_t color) {
  tft.fillRect(0, HEADER_H + 1, SCREEN_WIDTH, SCREEN_HEIGHT - HEADER_H - FOOTER_H - 1, CAT_BG);
  tft.setTextColor(color, CAT_BG);
  tft.setTextDatum(MC_DATUM);

#if USE_FREE_FONTS
  tft.setFreeFont(FSS12);
  tft.setTextSize(1);
#else
  tft.setTextFont(4);
  tft.setTextSize(1);
#endif
  
  tft.drawString(msg, SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2);
  tft.flush(); // status messages are shown immediately
}

// Small clock in the header, just left of the IP address
bool drawClock() {
  time_t now = time(nullptr);
  if (now < 1672531200L) return false; // not synced yet
  struct tm t;
  localtime_r(&now, &t);
  char buf[6];
  strftime(buf, sizeof(buf), "%H:%M", &t);

  tft.setFreeFont(FSS9);
  String networkInfo = (WiFi.status() == WL_CONNECTED) ? WiFi.localIP().toString() : String("No WiFi");
  int right = SCREEN_WIDTH - 8 - tft.textWidth(networkInfo) - 14;

  tft.setFreeFont(FSSB9);
  int w = tft.textWidth("00:00");
  int x = right - w;
  tft.fillRect(x - 18, 2, w + 20, HEADER_H - 4, CAT_SURFACE);

  // tiny clock icon
  int cx = x - 10, cy = HEADER_H / 2;
  tft.drawCircle(cx, cy, 5, CAT_ACCENT);
  tft.drawLine(cx, cy, cx, cy - 3, CAT_ACCENT);
  tft.drawLine(cx, cy, cx + 2, cy, CAT_ACCENT);

  tft.setTextColor(CAT_TEXT);
  tft.setTextDatum(MR_DATUM);
  tft.drawString(buf, right, HEADER_H / 2);
  return true;
}


// Padlock at the left of the header: open = pages rotate, closed = paused
void drawLockIcon() {
  const int x = 10, cy = HEADER_H / 2;
  const int bw = 14, bh = 10;           // body
  const int by = cy - 2;                // body top
  uint16_t c = pageLocked ? CAT_YELLOW : CAT_MUTED;

  tft.fillRect(0, 2, LOCK_ICON_W, HEADER_H - 4, CAT_SURFACE);

  // Shackle (U shape, 2 px thick). Open: raised and shifted to the right.
  int sx = x + 3 + (pageLocked ? 0 : 5);
  int sy = by - 9 - (pageLocked ? 0 : 3);
  tft.drawRoundRect(sx, sy, 8, 14, 4, c);
  tft.drawRoundRect(sx + 1, sy + 1, 6, 12, 3, c);
  if (!pageLocked) tft.fillRect(sx, sy + 8, 2, 6, CAT_SURFACE); // open leg out of the body

  // Body
  tft.fillRoundRect(x, by, bw, bh, 2, c);
  tft.fillCircle(x + bw / 2, by + 4, 1, CAT_SURFACE); // keyhole
}
