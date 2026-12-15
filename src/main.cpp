// =========================================================================
// ESP32 Web GUI - Stocks & Weather dashboard
// Target: Guition JC4827W543 (ESP32-S3, 4.3" 480x272 NV3041A, XPT2046)
// =========================================================================
#include <Arduino.h>
#include <SPI.h>
#include <XPT2046_Touchscreen.h>
#include <WiFi.h>
#include <AsyncTCP.h>
#include <HTTPClient.h>
#include <ESPAsyncWebServer.h>
#include <ArduinoJson.h>
#include <vector>
#include <esp_wifi.h>
#include <ESPmDNS.h> // For .local address
#include <LittleFS.h>
#include <FS.h>

// =========================================================================
// MODULE INCLUDES
// =========================================================================
#include "globals.h"
#include "config.h"
#include "secrets.h"
#include "utils.h"
#include "drawing.h"
#include "stocks.h"
#include "weather.h"
#include "web_server.h"
#include "persistence.h"
#include "power.h"
#include "updater.h"
#include "live.h"
#include "touch.h"

// =========================================================================
// GLOBAL OBJECT DEFINITIONS (Matching externs in globals.h)
// =========================================================================
// Hardware Objects
Display tft;
SPIClass touchSPI(HSPI);
XPT2046_Touchscreen ts(TOUCH_CS, TOUCH_IRQ);
AsyncWebServer server(80);

// Global State
Page currentPage = PAGE_STOCKS;
bool needsRedraw = true;
int cpuUsage = -1;
PerfStats perf = {};
bool pageLocked = false; // padlock: open by default
String lastTicker;          // Set by loadConfig
String lastWeatherLocation; // Set by loadConfig
bool inputUpdated = false;
bool weatherInputUpdated = false;
char upperString[100];

// Network State
String currentSsid;
String currentPass;

// Web requests handled by the main loop
volatile bool wifiConnectRequested = false;
String pendingSsid;
String pendingPass;
volatile bool otaInProgress = false;
volatile bool rebootRequested = false;

// Rotation Lists & State
std::vector<String> stockTickerList;
std::vector<String> weatherLocationList;
int currentStockIndex = 0;
int currentLocIndex = 0;
unsigned long rotationInterval = 60000;

// =========================================================================
// FILE-SCOPE STATIC VARIABLES
// =========================================================================
// Last access point used, kept in RTC memory (survives deep sleep): lets the
// board reconnect directly without scanning, which is unreliable with a
// weak signal.
struct WifiCache {
  uint32_t magic;
  char ssid[33];
  uint8_t bssid[6];
  uint8_t channel;
};
static const uint32_t WIFI_CACHE_MAGIC = 0x57494649;
RTC_DATA_ATTR static WifiCache wifiCache = {0};
static bool usingWifiCache = false;

static unsigned long lastRotationTime = 0;
static uint32_t drawnVersion = 0; // data version of what is on screen
static bool dataRedraw = false;   // redraw caused by new data (not by the user)
static uint32_t lastDrawAt = 0;

// =========================================================================
// FUNCTION PROTOTYPES
// =========================================================================
void checkTouch();
bool updateCpuUsage();
uint32_t currentDataVersion();
void drawCurrentPage();
void goToNextPage(bool advance);
void goToPrevPage();
void stepItem(Page page, int dir);
bool connectWifi(const String &ssid, const String &pass, uint32_t timeoutMs);
void handleWebRequests();
void wifiBeginWpa2(const String &ssid, const String &pass);
void saveWifiCache();

// =========================================================================
// SETUP
// =========================================================================
void setup() {
  // Logs must never slow the UI down: by default, when the USB cable is
  // plugged but nobody reads the port, each print blocks for up to 2 s once
  // the 256-byte buffer is full. With a 0 timeout they are dropped instead.
  Serial.setTxBufferSize(2048);
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);
  delay(300);
  Serial.println("\n=== ESP32 Web GUI (JC4827W543) ===");
  Serial.printf("PSRAM: %lu bytes\n", (unsigned long)ESP.getPsramSize());

#if SLEEP_BUTTON_ENABLED
  power_init();
#endif
  updater_init(); // data cache mutex (used by the web server too)

  // --- 1. Init Display ---
  if (!tft.begin()) {
    Serial.println("Display init FAILED");
  }

  // --- 2. Init Touch (own SPI bus) ---
  touchSPI.begin(TOUCH_SPI_SCLK, TOUCH_SPI_MISO, TOUCH_SPI_MOSI, TOUCH_CS);
  ts.begin(touchSPI);
  ts.setRotation(1);
  Serial.println("Touchscreen initialized.");

  // --- 3. Init Colors & Screen ---
  init_colors();
  tft.fillScreen(CAT_BG);
  drawHeader("Booting...");
  drawFooter(PAGE_STOCKS);
  drawStatusMessage("Loading settings...", CAT_MUTED);

  // --- 4. Load Config from Flash (WiFi, lists, timer) ---
  loadConfig();

  // Optional calibration made from /calibrate_touch (defaults otherwise)
  touch_load();

  if (!stockTickerList.empty()) lastTicker = stockTickerList[0];
  if (!weatherLocationList.empty()) lastWeatherLocation = weatherLocationList[0];

  // --- 5. Connect to WiFi ---
  // Log the exact reason of every WiFi disconnection / failed attempt
  WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info) {
    uint8_t r = info.wifi_sta_disconnected.reason;
    Serial.printf("\n[WiFi] disconnected, reason %u (%s), RSSI %d\n", r,
                  WiFi.disconnectReasonName((wifi_err_reason_t)r),
                  info.wifi_sta_disconnected.rssi);
  }, ARDUINO_EVENT_WIFI_STA_DISCONNECTED);
  WiFi.onEvent([](WiFiEvent_t event, WiFiEventInfo_t info) {
    saveWifiCache();
  }, ARDUINO_EVENT_WIFI_STA_GOT_IP);

  WiFi.mode(WIFI_STA);
  WiFi.setHostname("esp32-ticker");
  WiFi.setAutoReconnect(true);
  WiFi.setSleep(false); // WiFi modem sleep makes S3 association flaky
  delay(200);
  // With a weak signal the association can take ~1 minute: start it once
  // and let it run, never restart it (restarting resets the handshake).
  drawStatusMessage("Connecting to " + currentSsid + "...", CAT_MUTED);
  bool wifiOk = connectWifi(currentSsid, currentPass, 60000);
  if (!wifiOk) {
    Serial.println("WiFi not connected yet, continuing (it keeps trying in the background).");
  }
  Serial.print("IP Address: ");
  Serial.println(WiFi.localIP());

  // --- Start mDNS (Must be after WiFi connect) ---
  if (!MDNS.begin("esp32-ticker")) {
    Serial.println("Error setting up MDNS!");
  } else {
    Serial.println("mDNS responder started. Visit http://esp32-ticker.local");
    MDNS.addService("http", "tcp", 80);
  }

  // --- 6. Sync Time (needed for TLS certificate checks) ---
  drawHeader("Booting...");
  drawStatusMessage("Syncing Time...", CAT_MUTED);
  configTzTime(TIMEZONE, "pool.ntp.org", "time.google.com");

  time_t now = time(nullptr);
  int retries = 0;
  while (WiFi.status() == WL_CONNECTED && now < 1672531200L && retries < 30) {
    Serial.print(".");
    delay(500);
    now = time(nullptr);
    retries++;
  }
  if (now < 1672531200L) {
    // SNTP keeps running in the background and will sync once WiFi is up
    Serial.println("\nTime not synced yet (will sync once WiFi is up).");
  } else {
    Serial.println("\nTime synced!");
  }

  // --- 7. Start Web Server ---
  setup_web_server();
  Serial.println("Web server started.");

  // --- 8. Background data updater (keeps every page's data fresh) ---
  updater_start();

  // --- 9. Real-time prices (Finnhub WebSocket) ---
  live_start();
}

// =========================================================================
// MAIN LOOP (The State Machine)
// =========================================================================
void loop() {
  static uint32_t lastPass = millis();
  uint32_t pass = millis() - lastPass;
  lastPass = millis();
  if (pass > perf.maxLoopMs) perf.maxLoopMs = pass;

  if (lastRotationTime == 0) { // First-run initialization
    lastRotationTime = millis();
  }

  // 0. Requests coming from the web interface
  handleWebRequests();
  if (otaInProgress) {
    delay(10);
    return; // don't do network fetches while a firmware is being written
  }

  // 0b. WiFi (re)connection is handled in the background by the WiFi
  //     driver (auto-reconnect). Only kick it again after 2 minutes idle.
  static uint32_t lastWifiKick = millis();
  static bool wasConnected = (WiFi.status() == WL_CONNECTED);
  bool connected = (WiFi.status() == WL_CONNECTED);
  if (connected) {
    lastWifiKick = millis();
  } else if (millis() - lastWifiKick > 120000) {
    lastWifiKick = millis();
    Serial.println("WiFi still down after 2 min, restarting the connection...");
    WiFi.disconnect();
    delay(500);
    wifiBeginWpa2(currentSsid, currentPass);
  }
  if (connected && !wasConnected) {
    Serial.print("WiFi connected, IP: ");
    Serial.println(WiFi.localIP());
    needsRedraw = true; // refresh screen (header IP + data)
  }
  wasConnected = connected;

  // 0c. Touch calibration requested from the web page
  if (touchCalibrationRequested) {
    touchCalibrationRequested = false;
    touch_calibrate();
    needsRedraw = true;
  }

  // 1. BOOT button -> deep sleep, then user touch input
#if SLEEP_BUTTON_ENABLED
  power_check_button();
#endif
  checkTouch();

  // 2. One-off web stock fetch
  if (inputUpdated) {
    inputUpdated = false;
    currentPage = PAGE_STOCKS;
    needsRedraw = true;
    lastRotationTime = millis();
  }

  // 3. One-off web weather fetch
  if (weatherInputUpdated) {
    weatherInputUpdated = false;
    currentPage = PAGE_WEATHER;
    needsRedraw = true;
    lastRotationTime = millis();
  }

  // 4. Auto-rotation: Stocks -> Weather -> Overview -> Stocks ...
  if (!pageLocked && millis() - lastRotationTime > rotationInterval) {
    goToNextPage(true);
  }

  // 4a. Redraw (from the cache, instant) when the data on screen changed
  static uint32_t lastVersionCheck = 0;
  // (at most once per second: crypto can trade several times per second)
  if (!needsRedraw && millis() - lastVersionCheck > 250 && millis() - lastDrawAt >= 1000) {
    lastVersionCheck = millis();
    if (currentDataVersion() != drawnVersion) {
      needsRedraw = true;
      dataRedraw = true;
    }
  }

  // 4b. Keep the clock of the stock pages up to date (every minute)
  static int lastClockMinute = -1;
  if ((currentPage == PAGE_STOCKS || currentPage == PAGE_OVERVIEW) && !needsRedraw) {
    time_t now = time(nullptr);
    struct tm t;
    localtime_r(&now, &t);
    if (t.tm_min != lastClockMinute) {
      lastClockMinute = t.tm_min;
      if (drawClock()) tft.flush();
    }
  }

  // 4c. Chip usage shown in the footer (every 2 s)
  if (updateCpuUsage() && !needsRedraw) {
    drawCpuUsage(currentPage);
    tft.flush();
  }

  // 5. Redraw the screen if needed (from the cache: instant)
  if (needsRedraw) {
    needsRedraw = false;
    uint32_t t0 = millis();
    drawCurrentPage();
    uint32_t t1 = millis();
    tft.flush();
    lastDrawAt = millis();
    perf.drawMs = t1 - t0;
    perf.flushMs = lastDrawAt - t1;
    perf.frames = perf.frames + 1;
    if (!dataRedraw) Serial.printf("Page %d drawn in %lu ms\n", (int)currentPage, millis() - t0);
    // A refresh caused by new data must not delay the auto-rotation
    if (!dataRedraw) lastRotationTime = millis();
    dataRedraw = false;
  }

  delay(5);
}

// =========================================================================
// LOCAL-ONLY FUNCTIONS
// =========================================================================
// Starts a WiFi connection forcing WPA2-PSK. On WPA2/WPA3 "mixed" routers
// the ESP32 otherwise tries WPA3-SAE, which often times out (AUTH_EXPIRE)
// with a weak signal. WPA3 requires PMF: disabling PMF forces WPA2.
void wifiBeginWpa2(const String &ssid, const String &pass) {
  usingWifiCache = (wifiCache.magic == WIFI_CACHE_MAGIC && ssid == wifiCache.ssid);
  if (usingWifiCache) {
    Serial.printf("WiFi: direct connect to cached AP (channel %u)\n", wifiCache.channel);
    WiFi.begin(ssid.c_str(), pass.c_str(), wifiCache.channel, wifiCache.bssid, false);
  } else {
    WiFi.begin(ssid.c_str(), pass.c_str(), 0, nullptr, false /* don't connect yet */);
  }
  wifi_config_t conf;
  if (esp_wifi_get_config(WIFI_IF_STA, &conf) == ESP_OK) {
    conf.sta.pmf_cfg.capable = false;
    conf.sta.pmf_cfg.required = false;
    conf.sta.failure_retry_cnt = 3;
    esp_wifi_set_config(WIFI_IF_STA, &conf);
  }
  WiFi.setTxPower(WIFI_TX_POWER);
  esp_wifi_connect();
}

void saveWifiCache() {
  memset(&wifiCache, 0, sizeof(wifiCache));
  strncpy(wifiCache.ssid, WiFi.SSID().c_str(), sizeof(wifiCache.ssid) - 1);
  memcpy(wifiCache.bssid, WiFi.BSSID(), 6);
  wifiCache.channel = WiFi.channel();
  wifiCache.magic = WIFI_CACHE_MAGIC;
}

bool connectWifi(const String &ssid, const String &pass, uint32_t timeoutMs) {
  // Called only at boot and when the network is changed from the web page.
  // Starts ONE attempt and never interrupts it.
  wifiBeginWpa2(ssid, pass);
  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < timeoutMs) {
    delay(250);
    Serial.print(".");
    // Cached AP not answering (box moved to another channel?): forget it
    if (usingWifiCache && millis() - start > 15000) {
      Serial.println("\nWiFi: cached AP failed, normal scan instead");
      wifiCache.magic = 0;
      WiFi.disconnect();
      delay(300);
      wifiBeginWpa2(ssid, pass);
    }
  }
  Serial.println();
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("WiFi connected to '%s', RSSI %d dBm\n", ssid.c_str(), WiFi.RSSI());
    return true;
  }
  Serial.printf("WiFi '%s' not connected yet (status=%d), it keeps trying in the background\n",
                ssid.c_str(), WiFi.status());
  return false;
}

void handleWebRequests() {
  if (rebootRequested) {
    drawStatusMessage("Update OK, rebooting...", CAT_GREEN);
    delay(1000); // let the HTTP response go out
    ESP.restart();
  }

  static bool otaShown = false;
  if (otaInProgress && !otaShown) {
    otaShown = true;
    drawStatusMessage("OTA Update...", CAT_ACCENT);
  } else if (!otaInProgress && otaShown) {
    otaShown = false;
    drawStatusMessage("OTA Update failed", CAT_RED);
    needsRedraw = true;
  }

  if (wifiConnectRequested) {
    wifiConnectRequested = false;
    String newSsid = pendingSsid;
    String newPass = pendingPass;
    Serial.printf("Connecting to new network: %s\n", newSsid.c_str());
    drawStatusMessage("Connecting to " + newSsid + "...", CAT_ACCENT);

    WiFi.disconnect(); // switching network: stop the current connection first
    delay(500);
    if (connectWifi(newSsid, newPass, 45000)) {
      Serial.println("New network connected!");
      currentSsid = newSsid;
      currentPass = newPass;
      saveWifiConfig();
    } else {
      Serial.println("Failed to connect. Reverting to previous network.");
      drawStatusMessage("Connection Failed", CAT_RED);
      delay(1500);
      WiFi.disconnect();
      delay(500);
      connectWifi(currentSsid, currentPass, 45000);
    }
    updateHeaderIP();
    needsRedraw = true;
  }
}

// Move to the next page. When `advance` is true (auto-rotation) the page we
// leave moves on to its next item, so every stock/city gets its turn.
// Load = time not spent in the idle task of each core, over the last 2 s.
// Returns true when the displayed value changed.
bool updateCpuUsage() {
  static int64_t lastTime = 0;
  static uint32_t lastIdle[2] = {0, 0};
  int64_t now = esp_timer_get_time();
  if (now - lastTime < 2000000) return false;

  uint32_t idle = 0; // microseconds, both cores
  for (int core = 0; core < 2; core++) {
    uint32_t c = ulTaskGetIdleRunTimeCounterForCore(core);
    idle += c - lastIdle[core];
    lastIdle[core] = c;
  }
  bool first = (lastTime == 0);
  int64_t elapsed = (now - lastTime) * 2;
  lastTime = now;
  if (first) return false;

  int usage = constrain((int)(100 - (int64_t)idle * 100 / elapsed), 0, 100);
  bool changed = (usage != cpuUsage);
  cpuUsage = usage;
  return changed;
}

// Version of the data shown on the current page (changes when the
// background updater stores new data for it)
uint32_t currentDataVersion() {
  DataLock lock;
  uint32_t v = marketVersion;
  if (currentPage == PAGE_STOCKS) v += getStock(lastTicker).version;
  else if (currentPage == PAGE_WEATHER) v += getWeather(lastWeatherLocation).version;
  else for (const String &t : stockTickerList) v += getStock(t).version;
  return v;
}

// Draw the current page from the cache (no network: instant)
void drawCurrentPage() {
  DataLock lock;
  String key = (currentPage == PAGE_STOCKS) ? lastTicker
             : (currentPage == PAGE_WEATHER) ? lastWeatherLocation : String("");
  updater_setFocus(currentPage, key);

  if (currentPage == PAGE_STOCKS) displayTicker(getStock(lastTicker));
  else if (currentPage == PAGE_WEATHER) displayWeather(getWeather(lastWeatherLocation));
  else displayOverview();
  drawnVersion = currentDataVersion();
}

void goToNextPage(bool advance) {
  if (advance) {
    if (currentPage == PAGE_STOCKS) stepItem(PAGE_STOCKS, +1);
    if (currentPage == PAGE_WEATHER) stepItem(PAGE_WEATHER, +1);
  }
  currentPage = (currentPage == PAGE_STOCKS) ? PAGE_WEATHER
              : (currentPage == PAGE_WEATHER) ? PAGE_OVERVIEW : PAGE_STOCKS;
  needsRedraw = true;
  lastRotationTime = millis();
}

void goToPrevPage() {
  currentPage = (currentPage == PAGE_STOCKS) ? PAGE_OVERVIEW
              : (currentPage == PAGE_WEATHER) ? PAGE_STOCKS : PAGE_WEATHER;
  needsRedraw = true;
  lastRotationTime = millis();
}

// Previous / next stock or city
void stepItem(Page page, int dir) {
  DataLock lock; // the lists can be edited from the web page
  if (page == PAGE_STOCKS && !stockTickerList.empty()) {
    int n = stockTickerList.size();
    currentStockIndex = ((currentStockIndex + dir) % n + n) % n;
    lastTicker = stockTickerList[currentStockIndex];
  } else if (page == PAGE_WEATHER && !weatherLocationList.empty()) {
    int n = weatherLocationList.size();
    currentLocIndex = ((currentLocIndex + dir) % n + n) % n;
    lastWeatherLocation = weatherLocationList[currentLocIndex];
  }
}

// Touch zones: left third = previous item, middle = next page,
// right third = next item (on the overview: previous / next page)
void checkTouch() {
  int16_t x, y;
  if (touch_getTap(x, y)) {
      // Padlock (top-left, generous zone for the resistive panel)
      if (x < 110 && y < HEADER_H + 18) {
        pageLocked = !pageLocked;
        Serial.printf("Touch padlock -> rotation %s\n", pageLocked ? "PAUSED" : "resumed");
        drawLockIcon();
        tft.flush();
        lastRotationTime = millis();
        return;
      }

      const char *zone = (x < SCREEN_WIDTH / 3) ? "left" : (x > SCREEN_WIDTH * 2 / 3) ? "right" : "middle";
      Serial.printf("Touch %s\n", zone);

      if (x < SCREEN_WIDTH / 3) {
        if (currentPage == PAGE_OVERVIEW) { goToPrevPage(); return; }
        stepItem(currentPage, -1);
      } else if (x > SCREEN_WIDTH * 2 / 3) {
        if (currentPage == PAGE_OVERVIEW) { goToNextPage(false); return; }
        stepItem(currentPage, +1);
      } else {
        goToNextPage(false);
        return;
      }
      needsRedraw = true;
      lastRotationTime = millis();
  }
}
