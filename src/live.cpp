#include "live.h"
#include "updater.h"
#include "finance.h"
#include "config.h"
#include "secrets.h"
#include <WebSocketsClient.h>
#include <ArduinoJson.h>
#include <WiFi.h>
#include <vector>
#include <algorithm>

static WebSocketsClient ws;
static volatile bool s_connected = false;
static std::vector<String> s_subscribed;
static const size_t MAX_SYMBOLS = 50; // free plan limit

bool live_connected() { return s_connected; }

static void sendSub(const char *type, const String &symbol) {
  String msg = String("{\"type\":\"") + type + "\",\"symbol\":\"" + symbol + "\"}";
  ws.sendTXT(msg);
}

static void handleMessage(uint8_t *payload, size_t len) {
  StaticJsonDocument<128> filter;
  filter["type"] = true;
  filter["data"][0]["s"] = true;
  filter["data"][0]["p"] = true;
  DynamicJsonDocument doc(8192);
  if (deserializeJson(doc, payload, len, DeserializationOption::Filter(filter))) return;
  if (strcmp(doc["type"] | "", "trade") != 0) return; // "ping", errors...

  // Trades come in chronological order: keep the last price per symbol
  std::vector<std::pair<String, float>> last;
  for (JsonObject t : doc["data"].as<JsonArray>()) {
    String sym = t["s"] | "";
    float p = t["p"] | 0.0f;
    bool found = false;
    for (auto &e : last) if (e.first == sym) { e.second = p; found = true; }
    if (!found) last.push_back({sym, p});
  }
  DataLock lock;
  for (auto &e : last) applyLivePrice(e.first, e.second);
}

static void onEvent(WStype_t type, uint8_t *payload, size_t len) {
  switch (type) {
    case WStype_CONNECTED:
      Serial.println("[live] WebSocket connected");
      s_connected = true;
      s_subscribed.clear(); // (re)subscribe everything
      break;
    case WStype_DISCONNECTED:
      if (s_connected) Serial.println("[live] WebSocket disconnected");
      s_connected = false;
      s_subscribed.clear();
      break;
    case WStype_TEXT:
      handleMessage(payload, len);
      break;
    default:
      break;
  }
}

// Subscribe to every stock of the list + the one on screen
static void syncSubscriptions() {
  std::vector<String> wanted;
  {
    DataLock lock;
    for (const String &t : stockTickerList) wanted.push_back(toFinnhubSymbol(t));
    if (lastTicker.length()) wanted.push_back(toFinnhubSymbol(lastTicker));
  }
  std::sort(wanted.begin(), wanted.end());
  wanted.erase(std::unique(wanted.begin(), wanted.end()), wanted.end());
  if (wanted.size() > MAX_SYMBOLS) wanted.resize(MAX_SYMBOLS);

  for (const String &s : s_subscribed)
    if (std::find(wanted.begin(), wanted.end(), s) == wanted.end()) sendSub("unsubscribe", s);
  for (const String &s : wanted)
    if (std::find(s_subscribed.begin(), s_subscribed.end(), s) == s_subscribed.end()) {
      sendSub("subscribe", s);
      Serial.printf("[live] subscribed %s\n", s.c_str());
    }
  s_subscribed = wanted;
}

static void liveTask(void *) {
  bool started = false;
  uint32_t lastSync = 0;
  for (;;) {
    if (WiFi.status() != WL_CONNECTED || otaInProgress || time(nullptr) < 1672531200L) {
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }
    if (!started) {
      String url = String("/?token=") + finnhub_api_key;
      ws.beginSslWithCA("ws.finnhub.io", 443, url.c_str(), open_meteo_ca, "");
      ws.onEvent(onEvent);
      ws.setReconnectInterval(5000);
      ws.enableHeartbeat(15000, 5000, 2);
      started = true;
    }
    ws.loop();
    if (s_connected && millis() - lastSync > 1000) {
      lastSync = millis();
      syncSubscriptions();
    }
    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

void live_start() {
  if (!hasFinnhubKey()) {
    Serial.println("[live] no Finnhub key: real-time prices disabled");
    return;
  }
  // TLS + WebSocket: big stack, core 0 (the UI runs on core 1)
  xTaskCreatePinnedToCore(liveTask, "live", 12288, nullptr, 2, nullptr, 0);
}
