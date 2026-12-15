#include "stocks.h"
#include "globals.h"
#include "config.h"
#include "drawing.h"
#include "finance.h"
#include "live.h"
#include "Free_Fonts.h"
#include <time.h>

// =========================================================================
// Small drawing helpers
// =========================================================================

// Cut a string with "..." so it fits in maxW pixels (current font)
static String fitText(const String &s, int maxW) {
  if (tft.textWidth(s) <= maxW) return s;
  String t = s;
  while (t.length() > 0 && tft.textWidth(t + "...") > maxW) t.remove(t.length() - 1);
  t.trim();
  return t + "...";
}

static String fmtPrice(float v) {
  if (v >= 10000) return String(v, 0);
  if (v >= 1) return String(v, 2);
  return String(v, 4);
}

static String fmtChange(float d, float pct) {
  String sign = (d >= 0) ? "+" : "";
  return sign + String(d, fabs(d) >= 1000 ? 0 : 2) + " (" + sign + String(pct, 2) + "%)";
}

static uint16_t brandColor(const StockInfo &s) {
  if (s.ticker.equalsIgnoreCase("BTC")) return tft.color565(0xF7, 0x93, 0x1A);
  if (s.ticker.equalsIgnoreCase("ETH")) return tft.color565(0x62, 0x7E, 0xEA);
  if (s.ticker.equalsIgnoreCase("SOL")) return tft.color565(0x99, 0x45, 0xFF);
  if (s.ticker.equalsIgnoreCase("DOGE")) return tft.color565(0xC2, 0xA6, 0x33);
  return CAT_ACCENT;
}

// Company logo, or a coloured badge with the symbol's first letters
static void drawLogo(const StockInfo &s, int x, int y, int size) {
  if (s.logo && size == LOGO_SIZE) {
    tft.pushImage(x, y, LOGO_SIZE, LOGO_SIZE, s.logo);
    return;
  }
  if (s.logo && size == LOGO_SIZE / 2) {
    static uint16_t half[(LOGO_SIZE / 2) * (LOGO_SIZE / 2)];
    for (int j = 0; j < LOGO_SIZE / 2; j++)
      for (int i = 0; i < LOGO_SIZE / 2; i++)
        half[j * (LOGO_SIZE / 2) + i] = s.logo[(j * 2) * LOGO_SIZE + i * 2];
    tft.pushImage(x, y, LOGO_SIZE / 2, LOGO_SIZE / 2, half);
    return;
  }
  uint16_t c = brandColor(s);
  if (s.isCrypto) tft.fillCircle(x + size / 2, y + size / 2, size / 2, c);
  else tft.fillRoundRect(x, y, size, size, size / 6, c);

  String letters = s.ticker.substring(0, s.isCrypto ? 1 : 2);
  if (s.ticker.equalsIgnoreCase("BTC")) letters = "B";
  tft.setTextColor(CAT_BG);
  tft.setFreeFont(size >= 40 ? FSSB18 : FSSB9);
  tft.setTextDatum(MC_DATUM);
  tft.drawString(letters, x + size / 2, y + size / 2);
}

static bool isLive(const StockInfo &s) {
  return s.liveAt != 0 && millis() - s.liveAt < 60000;
}

// Coloured "pill" in the header: market status
static void drawHeaderPill(const String &text, uint16_t color) {
  tft.setFreeFont(FSS9);
  int w = tft.textWidth(text) + 26;
  int x = 128;
  int y = 6;
  tft.fillRoundRect(x, y, w, HEADER_H - 12, (HEADER_H - 12) / 2, CAT_BG);
  tft.fillCircle(x + 11, HEADER_H / 2, 4, color);
  tft.setTextColor(color);
  tft.setTextDatum(ML_DATUM);
  tft.drawString(text, x + 20, HEADER_H / 2);
}

static void drawMarketStatus(const StockInfo &s) {
  if (s.isCrypto) { drawHeaderPill("Crypto 24/7", CAT_GREEN); return; }
  const MarketStatus &m = marketStatus();
  if (!m.valid) return;
  if (m.holiday.length()) { drawHeaderPill("Closed: " + m.holiday.substring(0, 14), CAT_RED); return; }
  if (m.isOpen && m.session == "regular") drawHeaderPill("US market open", CAT_GREEN);
  else if (m.session == "pre-market") drawHeaderPill("US pre-market", CAT_YELLOW);
  else if (m.session == "post-market") drawHeaderPill("US after-hours", CAT_YELLOW);
  else drawHeaderPill("US market closed", CAT_RED);
}

// Low/High range bar with the current value as a dot
static void drawRangeBar(const char *label, float low, float high, float current, int y, uint16_t color) {
  const int barX = 150, barW = 190, barH = 6;

  tft.setFreeFont(FSS9);
  tft.setTextColor(CAT_MUTED);
  tft.setTextDatum(ML_DATUM);
  tft.drawString(label, 12, y);
  tft.setTextDatum(MR_DATUM);
  tft.drawString(fmtPrice(low), barX - 10, y);
  tft.setTextDatum(ML_DATUM);
  tft.drawString(fmtPrice(high), barX + barW + 10, y);

  tft.fillRoundRect(barX, y - barH / 2, barW, barH, barH / 2, CAT_SURFACE);
  if (high <= low) high = low + 0.01f;
  float p = (current - low) / (high - low);
  p = constrain(p, 0.0f, 1.0f);
  int px = barX + (int)(p * barW);
  tft.fillRoundRect(barX, y - barH / 2, max(px - barX, barH), barH, barH / 2, color);
  tft.fillCircle(px, y, 6, color);
  tft.drawCircle(px, y, 6, CAT_BG);
}

// "Label value" written in two colours, returns the end x
static int drawLabelValue(const String &label, const String &value, int x, int y, uint16_t valueColor) {
  tft.setFreeFont(FSS9);
  tft.setTextDatum(ML_DATUM);
  tft.setTextColor(CAT_MUTED);
  tft.drawString(label, x, y);
  x += tft.textWidth(label) + 6;
  tft.setFreeFont(FSSB9);
  tft.setTextColor(valueColor);
  tft.drawString(value, x, y);
  return x + tft.textWidth(value);
}

static String earningsText(const String &iso) {
  // iso = YYYY-MM-DD -> "27 Jan (46d)"
  static const char *M[] = {"Jan","Feb","Mar","Apr","May","Jun","Jul","Aug","Sep","Oct","Nov","Dec"};
  int y = iso.substring(0, 4).toInt(), m = iso.substring(5, 7).toInt(), d = iso.substring(8, 10).toInt();
  if (m < 1 || m > 12) return iso;
  struct tm t = {};
  t.tm_year = y - 1900; t.tm_mon = m - 1; t.tm_mday = d; t.tm_hour = 12;
  time_t when = mktime(&t); // local time, good enough for a day count
  long days = (long)((when - time(nullptr)) / 86400);
  String s = String(d) + " " + M[m - 1];
  if (days <= 0) s += " (today)";
  else s += " (" + String(days) + "d)";
  return s;
}

static void drawAnalysts(const StockInfo &s, int y) {
  int total = s.strongBuy + s.buy + s.hold + s.sell + s.strongSell;
  if (total <= 0) return;

  tft.setFreeFont(FSS9);
  tft.setTextColor(CAT_MUTED);
  tft.setTextDatum(ML_DATUM);
  tft.drawString("Analysts", 12, y);

  const int x0 = 150, w = 190, h = 10;
  const uint16_t colors[5] = {
    tft.color565(0x40, 0xA0, 0x2B), CAT_GREEN, CAT_YELLOW, tft.color565(0xFA, 0xB3, 0x87), CAT_RED
  };
  const int counts[5] = {s.strongBuy, s.buy, s.hold, s.sell, s.strongSell};
  int x = x0;
  for (int i = 0; i < 5; i++) {
    int seg = (i == 4) ? (x0 + w - x) : (counts[i] * w) / total;
    if (seg > 0) tft.fillRect(x, y - h / 2, seg, h, colors[i]);
    x += seg;
  }

  int buyPct = ((s.strongBuy + s.buy) * 100) / total;
  int sellPct = ((s.sell + s.strongSell) * 100) / total;
  String verdict;
  uint16_t vc;
  if (buyPct >= 60) { verdict = "Buy " + String(buyPct) + "%"; vc = CAT_GREEN; }
  else if (sellPct >= 40) { verdict = "Sell " + String(sellPct) + "%"; vc = CAT_RED; }
  else { verdict = "Hold " + String((s.hold * 100) / total) + "%"; vc = CAT_YELLOW; }
  tft.setFreeFont(FSSB9);
  tft.setTextColor(vc);
  tft.drawString(verdict, x0 + w + 10, y);
  tft.setFreeFont(FSS9);
  tft.setTextColor(CAT_MUTED);
  tft.drawString("(" + String(total) + ")", x0 + w + 10 + tft.textWidth(verdict) + 14, y);
}

// =========================================================================
// STOCK PAGE
// =========================================================================
void displayTicker(const StockInfo &s) {
  // "Stocks 2/5" when the ticker comes from the rotation list
  String title = "Stocks";
  for (size_t i = 0; i < stockTickerList.size(); i++) {
    if (stockTickerList[i] == s.ticker) {
      title += " " + String(i + 1) + "/" + String(stockTickerList.size());
      break;
    }
  }

  tft.fillScreen(CAT_BG);
  drawHeader(title);
  drawFooter(PAGE_STOCKS);
  drawMarketStatus(s);
  drawClock();

  if (!s.quote.valid) {
    tft.setFreeFont(FSS12);
    tft.setTextDatum(MC_DATUM);
    if (s.quoteFailed) {
      tft.setTextColor(CAT_RED);
      tft.drawString(s.ticker + ": data unavailable", SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2);
    } else {
      tft.setTextColor(CAT_MUTED);
      tft.drawString("Loading " + s.ticker + "...", SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2);
    }
    return;
  }

  const Quote &q = s.quote;
  uint16_t color = (q.change >= 0) ? CAT_GREEN : CAT_RED;

  // 1. Logo + ticker + company name
  drawLogo(s, 12, 40, LOGO_SIZE);
  tft.setTextDatum(TL_DATUM);
  tft.setFreeFont(FSSB18);
  tft.setTextColor(CAT_TEXT);
  tft.drawString(s.ticker, 72, 42);
  tft.setFreeFont(FSS9);
  tft.setTextColor(CAT_MUTED);
  String sub = s.name.length() ? s.name : s.exchange;
  tft.drawString(fitText(sub, 190), 72, 72);

  // 2. Price + change (right)
  tft.setTextDatum(MR_DATUM);
  tft.setFreeFont(FSSB24);
  tft.setTextColor(CAT_TEXT);
  tft.drawString("$" + fmtPrice(q.current), SCREEN_WIDTH - 12, 58);
  tft.setFreeFont(FSSB12);
  tft.setTextColor(color);
  tft.drawString(fmtChange(q.change, q.pct), SCREEN_WIDTH - 12, 92);
  if (isLive(s)) {
    // "LIVE" tag left of the change: price streamed in real time
    int x = SCREEN_WIDTH - 12 - tft.textWidth(fmtChange(q.change, q.pct)) - 12;
    tft.setFreeFont(FSSB9);
    int w = tft.textWidth("LIVE") + 18;
    tft.fillRoundRect(x - w, 92 - 10, w, 20, 10, CAT_SURFACE);
    tft.fillCircle(x - w + 9, 92, 3, CAT_RED);
    tft.setTextColor(CAT_RED);
    tft.setTextDatum(ML_DATUM);
    tft.drawString("LIVE", x - w + 15, 92);
  }

  // 3. Day range and 52-week range
  drawRangeBar(s.isCrypto ? "24h" : "Day", q.low, q.high, q.current, 122, color);
  if (s.has52w) {
    drawRangeBar("52 weeks", s.low52, s.high52, q.current, 148, CAT_BLUE);
  }

  // 4. Open / Prev close / Earnings
  int rowY = s.has52w ? 174 : 152;
  drawLabelValue("Open", fmtPrice(q.open), 12, rowY, CAT_TEXT);
  drawLabelValue("Prev", fmtPrice(q.prevClose), 160, rowY, CAT_TEXT);
  if (s.hasEarnings) {
    drawLabelValue("Earnings", earningsText(s.earningsDate), 300, rowY, CAT_ACCENT);
  }

  // 5. Analysts
  if (s.hasReco) drawAnalysts(s, rowY + 26);

  // 6. Latest news
  if (s.headline.length()) {
    int y = 230;
    tft.drawFastHLine(12, y - 14, SCREEN_WIDTH - 24, CAT_SURFACE);
    tft.setTextDatum(ML_DATUM);
    tft.setFreeFont(FSSB9);
    tft.setTextColor(CAT_ACCENT);
    String src = s.newsSource.length() ? s.newsSource : "News";
    tft.drawString(src, 12, y);
    int x = 12 + tft.textWidth(src) + 8;
    tft.setFreeFont(FSS9);
    tft.setTextColor(CAT_TEXT);
    tft.drawString(fitText(s.headline, SCREEN_WIDTH - 12 - x), x, y);
  } else if (!hasFinnhubKey()) {
    tft.setTextDatum(MC_DATUM);
    tft.setFreeFont(FSS9);
    tft.setTextColor(CAT_MUTED);
    tft.drawString("Add a Finnhub key in secrets.cpp for news, analysts, 52w...", SCREEN_WIDTH / 2, 230);
  }
}

// =========================================================================
// OVERVIEW PAGE: every stock of the rotation list on one screen
// =========================================================================
void displayOverview() {
  const int maxItems = 10;
  int n = min((int)stockTickerList.size(), maxItems);

  tft.fillScreen(CAT_BG);
  drawHeader("Overview");
  drawFooter(PAGE_OVERVIEW);
  drawClock();
  if (hasFinnhubKey()) {
    const MarketStatus &m = marketStatus();
    if (m.valid) {
      if (m.isOpen && m.session == "regular") drawHeaderPill("US market open", CAT_GREEN);
      else if (m.session == "pre-market") drawHeaderPill("US pre-market", CAT_YELLOW);
      else if (m.session == "post-market") drawHeaderPill("US after-hours", CAT_YELLOW);
      else drawHeaderPill("US market closed", CAT_RED);
    }
  }

  if (n == 0) {
    tft.setTextDatum(MC_DATUM);
    tft.setFreeFont(FSS12);
    tft.setTextColor(CAT_MUTED);
    tft.drawString("No stocks in the rotation list", SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2);
    return;
  }

  const int rows = 5, rowH = 41, top = HEADER_H + 4;
  const int colW = (SCREEN_WIDTH - 24) / 2;
  for (int i = 0; i < n; i++) {
    int col = i / rows, row = i % rows;
    int x0 = 12 + col * (colW + 0);
    int cy = top + row * rowH + rowH / 2;
    StockInfo &s = getStock(stockTickerList[i]);

    if (row > 0) tft.drawFastHLine(x0, top + row * rowH, colW - 8, CAT_SURFACE);
    drawLogo(s, x0, cy - 12, LOGO_SIZE / 2);

    tft.setTextDatum(ML_DATUM);
    tft.setFreeFont(FSSB12);
    tft.setTextColor(CAT_TEXT);
    tft.drawString(s.ticker, x0 + 32, cy);
    if (isLive(s)) tft.fillCircle(x0 + 32 + tft.textWidth(s.ticker) + 8, cy, 3, CAT_RED); // live dot

    if (!s.quote.valid) {
      tft.setFreeFont(FSS9);
      tft.setTextColor(s.quoteFailed ? CAT_RED : CAT_MUTED);
      tft.setTextDatum(MR_DATUM);
      tft.drawString(s.quoteFailed ? "n/a" : "...", x0 + colW - 12, cy);
      continue;
    }
    uint16_t c = s.quote.change >= 0 ? CAT_GREEN : CAT_RED;
    tft.setTextDatum(MR_DATUM);
    tft.setFreeFont(FSS9);
    tft.setTextColor(CAT_TEXT);
    tft.drawString(fmtPrice(s.quote.current), x0 + colW - 82, cy);

    // change % in a coloured pill
    String pct = (s.quote.pct >= 0 ? "+" : "") + String(s.quote.pct, 2) + "%";
    tft.setFreeFont(FSSB9);
    int pw = 70;
    tft.fillRoundRect(x0 + colW - 12 - pw, cy - 11, pw, 22, 6, CAT_SURFACE);
    tft.setTextColor(c);
    tft.setTextDatum(MC_DATUM);
    tft.drawString(pct, x0 + colW - 12 - pw / 2, cy);
  }
}
