#pragma once
#include <Arduino.h>

// =========================================================================
// Market data (Finnhub, with a Yahoo fallback for quotes when no key is set)
// Everything is cached so the screen can rotate quickly without hitting the
// API rate limit (60 calls/min on the free plan).
// =========================================================================

#define LOGO_SIZE 48

struct Quote {
  bool valid = false;
  float current = 0, change = 0, pct = 0, high = 0, low = 0, open = 0, prevClose = 0;
  uint32_t fetchedAt = 0;
};

struct StockInfo {
  String ticker;            // as entered by the user (e.g. "AAPL", "BTC")
  String symbol;            // Finnhub symbol (e.g. "BINANCE:BTCUSDT")
  bool isCrypto = false;
  String name;              // "Apple Inc.", "Bitcoin"
  String exchange;

  bool has52w = false;
  float high52 = 0, low52 = 0;

  bool hasReco = false;
  int strongBuy = 0, buy = 0, hold = 0, sell = 0, strongSell = 0;

  bool hasEarnings = false;
  String earningsDate;      // "2027-01-27"

  String headline;          // latest news
  String newsSource;

  uint16_t *logo = nullptr; // LOGO_SIZE x LOGO_SIZE RGB565 (PSRAM)
  bool logoTried = false;

  uint32_t infoFetchedAt = 0;
  uint32_t newsFetchedAt = 0;
  bool infoFetched = false;
  bool newsFetched = false;

  Quote quote;
  bool quoteFailed = false; // last quote request failed (unknown symbol...)
  uint32_t liveAt = 0;      // millis() of the last real-time trade (WebSocket)
  uint32_t version = 0;     // incremented on every update (screen refresh)
};

struct MarketStatus {
  bool valid = false;
  bool isOpen = false;
  String session;           // "pre-market", "regular", "post-market", ""
  String holiday;
  uint32_t fetchedAt = 0;
};

bool hasFinnhubKey();

// Returns the cache entry for a ticker (created on first use).
// Lock dataMutex (updater.h) around any access.
StockInfo &getStock(const String &ticker);

// Refresh helpers: network calls, run by the background updater on a COPY
// of the cache entry (each one respects its own cache duration)
bool updateQuote(StockInfo &s, uint32_t maxAgeMs);
void updateInfo(StockInfo &s);       // profile, logo, 52w, analysts, earnings (6 h)
void updateNews(StockInfo &s);       // latest headline (30 min)
bool updateMarketStatus(MarketStatus &m, uint32_t maxAgeMs); // network, on a copy
MarketStatus &marketStatus();          // cached value (lock dataMutex)

// Real-time trade from the WebSocket: updates every cache entry using this
// symbol (lock dataMutex). Returns true if something changed.
bool applyLivePrice(const String &symbol, float price);

// "BTC" -> "BINANCE:BTCUSDT" (known crypto shortcuts)
String toFinnhubSymbol(const String &ticker, bool *isCrypto = nullptr);
