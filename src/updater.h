#pragma once
#include <Arduino.h>
#include "globals.h"

// =========================================================================
// Background data updater
// A FreeRTOS task (core 0) keeps every stock, city and the market status
// up to date. The screen only draws from this cache, so changing page is
// instant. All cache accesses are protected by dataMutex.
// =========================================================================

// How long the data shown on screen is kept before being reloaded
#define REFRESH_QUOTES_MS   (60UL * 1000UL)        // prices: 1 min
#define REFRESH_MARKET_MS   (60UL * 1000UL)        // US market status: 1 min
#define REFRESH_WEATHER_MS  (30UL * 60UL * 1000UL) // weather: 30 min

extern SemaphoreHandle_t dataMutex;
extern volatile uint32_t marketVersion; // incremented when the market status changes

// Create the mutex: call at the very start of setup()
void updater_init();

// RAII lock: { DataLock lock; ... read/write the cache ... }
struct DataLock {
  DataLock() { xSemaphoreTakeRecursive(dataMutex, portMAX_DELAY); }
  ~DataLock() { xSemaphoreGiveRecursive(dataMutex); }
};

void updater_start();

// Tell the updater what is on screen: it is refreshed first
void updater_setFocus(Page page, const String &key);
