#include "updater.h"
#include "finance.h"
#include "weather.h"
#include <WiFi.h>
#include <vector>

SemaphoreHandle_t dataMutex = nullptr;
volatile uint32_t marketVersion = 0;

void updater_init() {
  if (!dataMutex) dataMutex = xSemaphoreCreateRecursiveMutex();
}

static Page s_focusPage = PAGE_STOCKS;
static String s_focusKey;

void updater_setFocus(Page page, const String &key) {
  DataLock lock;
  s_focusPage = page;
  s_focusKey = key;
}

// --- one stock: work on a copy, network calls without the lock ---------
static void refreshStock(const String &ticker) {
  StockInfo copy;
  {
    DataLock lock;
    copy = getStock(ticker);
  }
  // Unknown symbol: retry only once per refresh period
  if (copy.quoteFailed && millis() - copy.quote.fetchedAt < REFRESH_QUOTES_MS) return;

  uint32_t fetchStart = millis();
  uint32_t q0 = copy.quote.fetchedAt, i0 = copy.infoFetchedAt, n0 = copy.newsFetchedAt;
  updateQuote(copy, REFRESH_QUOTES_MS);
  updateInfo(copy);
  updateNews(copy);
  if (copy.quote.fetchedAt == q0 && copy.infoFetchedAt == i0 && copy.newsFetchedAt == n0) return;

  DataLock lock;
  StockInfo &dst = getStock(ticker);
  uint32_t v = dst.version;
  Quote live = dst.quote;
  uint32_t liveAt = dst.liveAt;
  dst = copy;
  dst.version = v + 1;
  dst.liveAt = liveAt;
  // A real-time trade arrived during the request: keep its price
  if (liveAt > fetchStart && live.valid && dst.quote.valid) {
    dst.quote.current = live.current;
    dst.quote.change = live.current - dst.quote.prevClose;
    dst.quote.pct = dst.quote.prevClose != 0 ? dst.quote.change / dst.quote.prevClose * 100.0f : 0;
    dst.quote.high = max(dst.quote.high, live.current);
    dst.quote.low = min(dst.quote.low, live.current);
  }
}

static void refreshWeather(const String &location) {
  WeatherData copy;
  {
    DataLock lock;
    copy = getWeather(location);
  }
  uint32_t t0 = copy.fetchedAt;
  updateWeather(copy, REFRESH_WEATHER_MS);
  if (copy.fetchedAt == t0) return;

  DataLock lock;
  WeatherData &dst = getWeather(location);
  uint32_t v = dst.version;
  dst = copy;
  dst.version = v + 1;
}

static void refreshMarket() {
  MarketStatus copy;
  {
    DataLock lock;
    copy = marketStatus();
  }
  uint32_t t0 = copy.fetchedAt;
  updateMarketStatus(copy, REFRESH_MARKET_MS);
  if (copy.fetchedAt == t0) return;
  DataLock lock;
  marketStatus() = copy;
  marketVersion++;
}

static void updaterTask(void *) {
  for (;;) {
    if (WiFi.status() != WL_CONNECTED || otaInProgress || time(nullptr) < 1672531200L) {
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }

    std::vector<String> stocks, cities;
    Page focusPage;
    String focusKey;
    {
      DataLock lock;
      stocks = stockTickerList;
      cities = weatherLocationList;
      focusPage = s_focusPage;
      focusKey = s_focusKey;
    }

    // 1. What is on screen first
    if (focusPage == PAGE_STOCKS && focusKey.length()) refreshStock(focusKey);
    if (focusPage == PAGE_WEATHER && focusKey.length()) refreshWeather(focusKey);
    refreshMarket();

    // 2. Then everything else (only expired data triggers a request).
    //    The focus is re-checked between items so a page change is served fast.
    for (const String &t : stocks) {
      refreshStock(t);
      DataLock lock;
      if (s_focusKey != focusKey) break;
    }
    for (const String &c : cities) {
      refreshWeather(c);
      DataLock lock;
      if (s_focusKey != focusKey) break;
    }

    vTaskDelay(pdMS_TO_TICKS(300));
  }
}

void updater_start() {
  updater_init();
  // TLS needs a big stack; core 0 = WiFi core, the UI runs on core 1
  xTaskCreatePinnedToCore(updaterTask, "updater", 16384, nullptr, 1, nullptr, 0);
}
