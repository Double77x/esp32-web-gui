#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include "utils.h"
#include "config.h" // For ALLOW_INSECURE_TEST
#include "globals.h" // For Serial

// Move the function HTTPSRequest() from your .ino file here
String HTTPSRequest(String url, const char* root_ca) {
  String response = "";
  WiFiClientSecure client;

#if ALLOW_INSECURE_TEST
  client.setInsecure();
  Serial.println("WARNING: TLS certificate verification DISABLED (ALLOW_INSECURE_TEST=1)");
#else
  if (root_ca != nullptr) {
    client.setCACert(root_ca);
    Serial.println("Using embedded CA");
  } else {
    Serial.println("ERROR: No root CA provided!");
    return "Error: No CA";
  }
#endif

  client.setTimeout(10); // seconds

  HTTPClient http;
  http.setTimeout(10000);       // ms
  http.setConnectTimeout(8000); // ms
  http.begin(client, url);
  http.setUserAgent("Mozilla/5.0 (ESP32)"); // some APIs (Yahoo) reject requests without one

  int httpCode = http.GET();

  if (httpCode > 0) {
    Serial.printf("HTTP GET code: %d\n", httpCode);
    response = http.getString();
  } else {
    Serial.printf("GET request failed, code: %d, error: %s\n", httpCode, http.errorToString(httpCode).c_str());
  }

  http.end();
  return response;
}

// Move the function to_upper() from your .ino file here
void to_upper(const char *str, char *out_str)
{
  while(*str != 0) {
    *out_str = toupper(*str);
    ++str;
    ++out_str;
  }
  *out_str = 0;
}

// Move the function truncateDecimal() from your .ino file here
float truncateDecimal(float value) {
    return (int)(value * 100) / 100.0;
}
// =========================================================================
// HTTPS download into a zero-terminated PSRAM buffer (free() it after use).
// HTTPClient::getString() busy-waits for the data: on a slow network it
// starves core 0 and the task watchdog reboots the board. This loop sleeps
// while waiting instead.
// =========================================================================
bool httpsGetBytes(const String &url, const char *root_ca, uint8_t **out, size_t *outLen, size_t maxLen) {
  *out = nullptr;
  *outLen = 0;
  WiFiClientSecure client;
  client.setCACert(root_ca);

  HTTPClient http;
  http.setTimeout(10000);
  http.setConnectTimeout(8000);
  http.useHTTP10(true); // no chunked encoding: the stream is the raw body
  if (!http.begin(client, url)) return false;
  http.setUserAgent("Mozilla/5.0 (ESP32)");

  int code = http.GET();
  if (code != 200) {
    Serial.printf("HTTP %d\n", code);
    http.end();
    return false;
  }

  const int len = http.getSize(); // -1 if unknown: read until the server closes
  if (len > 0 && (size_t)len > maxLen) { http.end(); return false; }
  size_t cap = (len > 0) ? (size_t)len : 16384;
  uint8_t *buf = (uint8_t *)ps_malloc(cap + 1);
  if (!buf) { http.end(); return false; }

  auto *stream = http.getStreamPtr();
  size_t got = 0;
  bool ok = true;
  uint32_t lastData = millis(), lastYield = millis();
  while (len <= 0 || got < (size_t)len) {
    int avail = stream->available();
    if (avail > 0) {
      if (got == cap) { // unknown size: grow the buffer
        if (cap >= maxLen) { ok = false; break; }
        cap = min(cap * 2, maxLen);
        uint8_t *bigger = (uint8_t *)ps_realloc(buf, cap + 1);
        if (!bigger) { ok = false; break; }
        buf = bigger;
      }
      int n = stream->read(buf + got, min((size_t)avail, cap - got));
      if (n > 0) { got += n; lastData = millis(); }
    } else if (!stream->connected()) {
      break;
    } else if (millis() - lastData > 10000) {
      Serial.println("HTTPS: timeout while receiving");
      ok = false;
      break;
    } else {
      vTaskDelay(pdMS_TO_TICKS(5));
      lastYield = millis();
    }
    if (millis() - lastYield > 50) { // fast network: still let core 0 breathe
      vTaskDelay(1);
      lastYield = millis();
    }
  }
  http.end();

  if (!ok || got == 0 || (len > 0 && got != (size_t)len)) { free(buf); return false; }
  buf[got] = 0;
  *out = buf;
  *outLen = got;
  return true;
}

// =========================================================================
// JSON request: only the fields listed in `filter` are kept (some Finnhub
// answers are several hundred KB).
// =========================================================================
bool httpsGetJson(const String &url, const char *root_ca, JsonDocument &doc, const JsonDocument *filter) {
  uint8_t *body = nullptr;
  size_t len = 0;
  if (!httpsGetBytes(url, root_ca, &body, &len, 1024 * 1024)) return false;
  const char *json = (const char *)body; // const: strings are copied into doc
  DeserializationError err = filter
    ? deserializeJson(doc, json, len, DeserializationOption::Filter(*filter))
    : deserializeJson(doc, json, len);
  free(body);
  if (err) Serial.printf("JSON error: %s (%u bytes)\n", err.c_str(), (unsigned)len);
  return !err;
}

// =========================================================================
// The fonts only contain ASCII: convert common UTF-8 punctuation and drop
// everything else (news headlines, company names, city names).
// =========================================================================
String asciiOnly(const String &in) {
  String out;
  out.reserve(in.length());
  for (size_t i = 0; i < in.length(); i++) {
    uint8_t c = in[i];
    if (c < 0x80) { out += (char)c; continue; }
    // 3-byte sequences E2 80 xx: quotes, dashes, ellipsis
    if (c == 0xE2 && i + 2 < in.length() && (uint8_t)in[i + 1] == 0x80) {
      uint8_t d = in[i + 2];
      if (d == 0x98 || d == 0x99) out += '\'';
      else if (d == 0x9C || d == 0x9D) out += '"';
      else if (d == 0x93 || d == 0x94) out += '-';
      else if (d == 0xA6) out += "...";
      i += 2;
      continue;
    }
    // 2-byte Latin-1 letters (C3 xx): strip accents
    if (c == 0xC3 && i + 1 < in.length()) {
      uint8_t d = (uint8_t)in[i + 1] + 0x40;
      const char *from = "\xC0\xC1\xC2\xC3\xC4\xC5\xC7\xC8\xC9\xCA\xCB\xCC\xCD\xCE\xCF\xD1\xD2\xD3\xD4\xD5\xD6\xD9\xDA\xDB\xDC\xE0\xE1\xE2\xE3\xE4\xE5\xE7\xE8\xE9\xEA\xEB\xEC\xED\xEE\xEF\xF1\xF2\xF3\xF4\xF5\xF6\xF9\xFA\xFB\xFC";
      const char *to   = "AAAAAACEEEEIIIINOOOOOUUUUaaaaaaceeeeiiiinooooouuuu";
      const char *p = strchr(from, d);
      if (p) out += to[p - from];
      i += 1;
      continue;
    }
    // skip the rest of any other multi-byte sequence
    while (i + 1 < in.length() && ((uint8_t)in[i + 1] & 0xC0) == 0x80) i++;
  }
  return out;
}
