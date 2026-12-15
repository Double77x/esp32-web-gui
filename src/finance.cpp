#include "finance.h"
#include "config.h"
#include "secrets.h"
#include "utils.h"
#include <ArduinoJson.h>
#include <PNGdec.h>
#include <vector>
#include <time.h>

static const char *FINNHUB = "https://finnhub.io/api/v1/";

static const uint32_t INFO_TTL   = 6UL * 3600UL * 1000UL; // profile, 52w, analysts, earnings
static const uint32_t NEWS_TTL   = 30UL * 60UL * 1000UL;

static std::vector<StockInfo *> s_stocks;
static MarketStatus s_market;

// -------------------------------------------------------------------------
bool hasFinnhubKey() {
  return finnhub_api_key != nullptr && strlen(finnhub_api_key) > 0 &&
         strcmp(finnhub_api_key, "YOUR_FINNHUB_API_KEY") != 0;
}

static String tokenParam() { return String("&token=") + finnhub_api_key; }

static bool isExpired(uint32_t at, bool done, uint32_t ttl) {
  return !done || millis() - at > ttl;
}

// Date as YYYY-MM-DD, `days` from today (UTC)
static String isoDate(int days) {
  time_t t = time(nullptr) + (time_t)days * 86400;
  struct tm tmv;
  gmtime_r(&t, &tmv);
  char buf[11];
  strftime(buf, sizeof(buf), "%Y-%m-%d", &tmv);
  return String(buf);
}

// -------------------------------------------------------------------------
// Crypto shortcuts: type "BTC" in the web page instead of BINANCE:BTCUSDT
// -------------------------------------------------------------------------
struct CryptoAlias { const char *ticker; const char *name; };
static const CryptoAlias CRYPTOS[] = {
  {"BTC", "Bitcoin"}, {"ETH", "Ethereum"}, {"SOL", "Solana"}, {"XRP", "XRP"},
  {"BNB", "BNB"}, {"DOGE", "Dogecoin"}, {"ADA", "Cardano"}, {"LTC", "Litecoin"},
  {"DOT", "Polkadot"}, {"AVAX", "Avalanche"}, {"LINK", "Chainlink"},
};

String toFinnhubSymbol(const String &ticker, bool *isCrypto) {
  String t = ticker;
  t.toUpperCase();
  if (t.indexOf(':') >= 0) {            // already an exchange symbol
    if (isCrypto) *isCrypto = t.startsWith("BINANCE:") || t.startsWith("COINBASE:") || t.startsWith("KRAKEN:");
    return t;
  }
  for (auto &c : CRYPTOS) {
    if (t == c.ticker) {
      if (isCrypto) *isCrypto = true;
      return String("BINANCE:") + t + "USDC";
    }
  }
  if (isCrypto) *isCrypto = false;
  return t;
}

static String cryptoName(const String &ticker) {
  for (auto &c : CRYPTOS) if (ticker.equalsIgnoreCase(c.ticker)) return c.name;
  return ticker;
}

StockInfo &getStock(const String &ticker) {
  for (auto *s : s_stocks) if (s->ticker == ticker) return *s;
  StockInfo *s = new StockInfo();
  s->ticker = ticker;
  s->symbol = toFinnhubSymbol(ticker, &s->isCrypto);
  if (s->isCrypto) {
    s->name = cryptoName(ticker);
    s->exchange = "Crypto - Binance";
  }
  s_stocks.push_back(s);
  return *s;
}

// -------------------------------------------------------------------------
// Real-time price (WebSocket trades)
// -------------------------------------------------------------------------
bool applyLivePrice(const String &symbol, float price) {
  bool changed = false;
  for (auto *s : s_stocks) {
    if (s->symbol != symbol || !s->quote.valid || price <= 0) continue;
    Quote &q = s->quote;
    if (q.current != price) changed = true;
    q.current = price;
    q.change = price - q.prevClose;
    q.pct = q.prevClose != 0 ? q.change / q.prevClose * 100.0f : 0;
    if (price > q.high) q.high = price;
    if (q.low <= 0 || price < q.low) q.low = price;
    s->liveAt = millis();
    if (changed) s->version++;
  }
  return changed;
}

// -------------------------------------------------------------------------
// Quotes
// -------------------------------------------------------------------------
static bool quoteFinnhub(StockInfo &s, Quote &q) {
  StaticJsonDocument<384> doc;
  if (!httpsGetJson(String(FINNHUB) + "quote?symbol=" + s.symbol + tokenParam(), test_root_ca, doc)) return false;
  if (doc["c"].as<float>() == 0.0 && doc["h"].as<float>() == 0.0) {
    Serial.printf("Finnhub: no data for %s\n", s.symbol.c_str());
    return false;
  }
  q.current = doc["c"]; q.change = doc["d"]; q.pct = doc["dp"];
  q.high = doc["h"]; q.low = doc["l"]; q.open = doc["o"]; q.prevClose = doc["pc"];
  return true;
}

static bool quoteYahoo(StockInfo &s, Quote &q) {
  String sym = s.isCrypto ? s.ticker + "-USD" : s.ticker;
  StaticJsonDocument<256> filter;
  JsonObject fMeta = filter["chart"]["result"][0].createNestedObject("meta");
  fMeta["regularMarketPrice"] = true;
  fMeta["regularMarketDayHigh"] = true;
  fMeta["regularMarketDayLow"] = true;
  fMeta["chartPreviousClose"] = true;
  filter["chart"]["result"][0]["indicators"]["quote"][0]["open"] = true;

  DynamicJsonDocument doc(1024);
  String url = "https://query1.finance.yahoo.com/v8/finance/chart/" + sym + "?range=1d&interval=1d";
  if (!httpsGetJson(url, yahoo_ca, doc, &filter)) return false;
  JsonObject meta = doc["chart"]["result"][0]["meta"];
  if (meta.isNull() || meta["regularMarketPrice"].isNull()) return false;

  q.current = meta["regularMarketPrice"];
  q.high = meta["regularMarketDayHigh"];
  q.low = meta["regularMarketDayLow"];
  q.prevClose = meta["chartPreviousClose"];
  q.open = doc["chart"]["result"][0]["indicators"]["quote"][0]["open"][0] | q.current;
  q.change = q.current - q.prevClose;
  q.pct = q.prevClose != 0 ? q.change / q.prevClose * 100.0f : 0;
  return true;
}

bool updateQuote(StockInfo &s, uint32_t maxAgeMs) {
  if (s.quote.valid && millis() - s.quote.fetchedAt < maxAgeMs) return true;
  Quote q;
  bool ok = hasFinnhubKey() ? quoteFinnhub(s, q) : quoteYahoo(s, q);
  if (ok) {
    q.valid = true;
    q.fetchedAt = millis();
    s.quote = q;
    s.quoteFailed = false;
  } else {
    s.quoteFailed = true;
    s.quote.fetchedAt = millis(); // don't retry an unknown symbol in a loop
  }
  return ok;
}

// -------------------------------------------------------------------------
// Logo: download the PNG (1000x1000) and shrink it to LOGO_SIZE
// -------------------------------------------------------------------------
struct LogoCtx {
  PNG *png;
  uint16_t *out;
  uint16_t *line;
  int srcW, srcH;
  int nextRow;
};

static int logoDraw(PNGDRAW *d) {
  LogoCtx *c = (LogoCtx *)d->pUser;
  if (c->nextRow >= LOGO_SIZE) return 1;
  // Only convert source lines that are actually sampled
  if ((c->nextRow * c->srcH) / LOGO_SIZE != d->y) return 1;
  c->png->getLineAsRGB565(d, c->line, PNG_RGB565_LITTLE_ENDIAN, 0xFFFFFFFF);
  while (c->nextRow < LOGO_SIZE && (c->nextRow * c->srcH) / LOGO_SIZE == d->y) {
    for (int x = 0; x < LOGO_SIZE; x++) {
      c->out[c->nextRow * LOGO_SIZE + x] = c->line[(x * c->srcW) / LOGO_SIZE];
    }
    c->nextRow++;
  }
  return 1;
}

static uint16_t *loadLogo(const String &url) {
  uint8_t *data = nullptr;
  size_t len = 0;
  if (!httpsGetBytes(url, test_root_ca, &data, &len, 300000)) return nullptr;

  uint16_t *result = nullptr;
  PNG *png = new PNG();
  if (png && png->openRAM(data, len, logoDraw) == PNG_SUCCESS) {
    LogoCtx ctx;
    ctx.png = png;
    ctx.srcW = png->getWidth();
    ctx.srcH = png->getHeight();
    ctx.nextRow = 0;
    ctx.out = (uint16_t *)ps_malloc(LOGO_SIZE * LOGO_SIZE * 2);
    ctx.line = (uint16_t *)malloc(ctx.srcW * 2);
    if (ctx.out && ctx.line && png->decode(&ctx, 0) == PNG_SUCCESS && ctx.nextRow == LOGO_SIZE) {
      result = ctx.out;
    } else {
      Serial.printf("Logo decode failed (%dx%d)\n", ctx.srcW, ctx.srcH);
      free(ctx.out);
    }
    free(ctx.line);
    png->close();
  }
  delete png;
  free(data);
  return result;
}

// -------------------------------------------------------------------------
// Company info (profile + logo, 52-week range, analysts, earnings)
// -------------------------------------------------------------------------
void updateInfo(StockInfo &s) {
  if (!hasFinnhubKey() || !isExpired(s.infoFetchedAt, s.infoFetched, INFO_TTL)) return;
  s.infoFetched = true;
  s.infoFetchedAt = millis();
  if (s.isCrypto) return; // no company data for crypto

  // Profile: name, exchange, logo URL
  {
    StaticJsonDocument<128> filter;
    filter["name"] = true;
    filter["exchange"] = true;
    filter["logo"] = true;
    DynamicJsonDocument doc(1024);
    if (httpsGetJson(String(FINNHUB) + "stock/profile2?symbol=" + s.symbol + tokenParam(), test_root_ca, doc, &filter)) {
      if (!doc["name"].isNull()) s.name = asciiOnly(doc["name"].as<String>());
      if (!doc["exchange"].isNull()) s.exchange = asciiOnly(doc["exchange"].as<String>());
      String logoUrl = doc["logo"] | "";
      if (!s.logoTried && logoUrl.length() > 0) {
        s.logoTried = true;
        s.logo = loadLogo(logoUrl);
      }
    }
  }

  // 52-week range (the full answer is ~250 KB: keep only 2 values)
  {
    StaticJsonDocument<128> filter;
    filter["metric"]["52WeekHigh"] = true;
    filter["metric"]["52WeekLow"] = true;
    StaticJsonDocument<256> doc;
    if (httpsGetJson(String(FINNHUB) + "stock/metric?symbol=" + s.symbol + "&metric=all" + tokenParam(), test_root_ca, doc, &filter)) {
      if (!doc["metric"]["52WeekHigh"].isNull()) {
        s.high52 = doc["metric"]["52WeekHigh"];
        s.low52 = doc["metric"]["52WeekLow"];
        s.has52w = s.high52 > 0;
      }
    }
  }

  // Analyst recommendations (latest month)
  {
    DynamicJsonDocument doc(4096);
    if (httpsGetJson(String(FINNHUB) + "stock/recommendation?symbol=" + s.symbol + tokenParam(), test_root_ca, doc)) {
      JsonObject r = doc[0];
      if (!r.isNull()) {
        s.strongBuy = r["strongBuy"]; s.buy = r["buy"]; s.hold = r["hold"];
        s.sell = r["sell"]; s.strongSell = r["strongSell"];
        s.hasReco = (s.strongBuy + s.buy + s.hold + s.sell + s.strongSell) > 0;
      }
    }
  }

  // Next earnings date (within 120 days)
  {
    StaticJsonDocument<128> filter;
    filter["earningsCalendar"][0]["date"] = true;
    DynamicJsonDocument doc(2048);
    String url = String(FINNHUB) + "calendar/earnings?symbol=" + s.symbol +
                 "&from=" + isoDate(0) + "&to=" + isoDate(120) + tokenParam();
    if (httpsGetJson(url, test_root_ca, doc, &filter)) {
      String best;
      for (JsonObject e : doc["earningsCalendar"].as<JsonArray>()) {
        String d = e["date"] | "";
        if (d.length() == 10 && (best.length() == 0 || d < best)) best = d;
      }
      s.hasEarnings = best.length() > 0;
      s.earningsDate = best;
    }
  }
}

// -------------------------------------------------------------------------
// Latest news headline
// -------------------------------------------------------------------------
void updateNews(StockInfo &s) {
  if (!hasFinnhubKey() || !isExpired(s.newsFetchedAt, s.newsFetched, NEWS_TTL)) return;
  s.newsFetched = true;
  s.newsFetchedAt = millis();

  StaticJsonDocument<128> filter;
  filter[0]["headline"] = true;
  filter[0]["source"] = true;
  filter[0]["datetime"] = true;
  DynamicJsonDocument doc(48 * 1024); // PSRAM

  String url;
  if (s.isCrypto) {
    url = String(FINNHUB) + "news?category=crypto" + tokenParam();
  } else {
    url = String(FINNHUB) + "company-news?symbol=" + s.symbol +
          "&from=" + isoDate(-3) + "&to=" + isoDate(0) + tokenParam();
  }
  if (!httpsGetJson(url, test_root_ca, doc, &filter)) return;

  // Newest article
  long bestTime = 0;
  for (JsonObject n : doc.as<JsonArray>()) {
    long t = n["datetime"] | 0L;
    if (t > bestTime) {
      bestTime = t;
      s.headline = asciiOnly(n["headline"] | "");
      s.newsSource = asciiOnly(n["source"] | "");
    }
  }
}

// -------------------------------------------------------------------------
// US market status
// -------------------------------------------------------------------------
MarketStatus &marketStatus() { return s_market; }

bool updateMarketStatus(MarketStatus &m, uint32_t maxAgeMs) {
  if (!hasFinnhubKey()) return false;
  if (m.valid && millis() - m.fetchedAt < maxAgeMs) return true;

  StaticJsonDocument<384> doc;
  if (!httpsGetJson(String(FINNHUB) + "stock/market-status?exchange=US" + tokenParam(), test_root_ca, doc)) return false;
  m.valid = true;
  m.isOpen = doc["isOpen"] | false;
  m.session = doc["session"] | "";
  m.holiday = doc["holiday"].isNull() ? "" : asciiOnly(doc["holiday"].as<String>());
  m.fetchedAt = millis();
  return true;
}
