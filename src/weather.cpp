#include "weather.h"
#include "globals.h"    // For tft, colors, etc.
#include "config.h"     // For CAs
#include "drawing.h"    // For drawHeader, etc.
#include "utils.h"      // For HTTPSRequest
#include <ArduinoJson.h>
#include "Free_Fonts.h" // For FSSB12, FSSB18, etc.
#include <time.h>       // For gmtime()
#include <vector>

// --- HELPER: Convert WMO code to Text ---
String getWeatherDescription(int code) {
  if (code == 0) return "Sunny";
  if (code == 1) return "Mostly Sunny";
  if (code == 2) return "Cloudy";
  if (code == 3) return "Overcast";
  if (code == 45 || code == 48) return "Fog";
  if (code >= 51 && code <= 57) return "Drizzle";
  if (code >= 61 && code <= 67) return "Rain";
  if (code >= 71 && code <= 77) return "Snow";
  if (code >= 80 && code <= 82) return "Showers";
  if (code >= 85 && code <= 86) return "Snow Showers";
  if (code >= 95 && code <= 99) return "Storms";
  return "Unknown";
}

// --- HELPER: Get Day Name ---
String getDayOfWeek(time_t unixtime) {
  struct tm * timeinfo;
  timeinfo = gmtime(&unixtime);
  switch(timeinfo->tm_wday) {
    case 0: return "SUN";
    case 1: return "MON";
    case 2: return "TUE";
    case 3: return "WED";
    case 4: return "THU";
    case 5: return "FRI";
    case 6: return "SAT";
    default: return "???";
  }
}

// --- HELPER: Draw Geometric Weather Icons ---
void drawWeatherIcon(int x, int y, int code, int size, bool isNight) {
  int r = size / 2; 
  
  // 0: Clear Sky (Sun)
  if (code == 0 || code == 1) {
    tft.fillCircle(x, y, r, CAT_YELLOW);
    if (code == 0) tft.drawCircle(x, y, r + 4, CAT_YELLOW);
  }
  
  // 2, 3, 45, 48: Cloudy / Fog
  else if (code == 2 || code == 3 || code == 45 || code == 48) {
    tft.fillCircle(x - (r/2), y + (r/4), r * 0.8, CAT_GREY); // Left puff
    tft.fillCircle(x + (r/2), y + (r/4), r * 0.8, CAT_GREY); // Right puff
    tft.fillCircle(x, y - (r/4), r, (code == 2) ? CAT_WHITE : CAT_GREY); // Main puff
  }
  
  // 51-67, 80-82: Rain
  else if ((code >= 51 && code <= 67) || (code >= 80 && code <= 82)) {
    // Cloud Base
    tft.fillCircle(x - (r/2), y, r * 0.7, CAT_GREY); 
    tft.fillCircle(x + (r/2), y, r * 0.7, CAT_GREY);
    tft.fillCircle(x, y - (r/4), r * 0.8, CAT_WHITE);
    // Rain Drops
    tft.drawLine(x - 5, y + r, x - 5, y + r + (r/2), CAT_BLUE);
    tft.drawLine(x + 5, y + r, x + 5, y + r + (r/2), CAT_BLUE);
    tft.drawLine(x, y + r + 5, x, y + r + (r/2) + 5, CAT_BLUE);
  }
  
  // 71-77, 85-86: Snow
  else if ((code >= 71 && code <= 77) || (code >= 85 && code <= 86)) {
    // Cloud Base
    tft.fillCircle(x - (r/2), y, r * 0.7, CAT_GREY); 
    tft.fillCircle(x + (r/2), y, r * 0.7, CAT_GREY);
    tft.fillCircle(x, y - (r/4), r * 0.8, CAT_WHITE);
    // Snowflakes (White dots)
    tft.fillCircle(x - 5, y + r, 2, CAT_WHITE);
    tft.fillCircle(x + 5, y + r, 2, CAT_WHITE);
    tft.fillCircle(x, y + r + 5, 2, CAT_WHITE);
  }
  
  // 95-99: Thunderstorm
  else if (code >= 95 && code <= 99) {
    // Dark Cloud
    tft.fillCircle(x - (r/2), y, r * 0.7, 0x528A); 
    tft.fillCircle(x + (r/2), y, r * 0.7, 0x528A);
    tft.fillCircle(x, y - (r/4), r * 0.8, 0x7BEF);
    // Lightning Bolt (Yellow ZigZag)
    tft.drawLine(x, y + (r/2), x - 5, y + r, CAT_YELLOW);
    tft.drawLine(x - 5, y + r, x + 5, y + r, CAT_YELLOW);
    tft.drawLine(x + 5, y + r, x, y + r + (r/2) + 5, CAT_YELLOW);
  }
  else {
     // Unknown
     tft.setTextColor(CAT_TEXT);
     tft.drawString("?", x, y);
  }
}

// =========================================================================
// DATA (cache filled by the background updater, see updater.cpp)
// =========================================================================
static std::vector<WeatherData *> s_weather;

WeatherData &getWeather(const String &location) {
  for (auto *w : s_weather) if (w->location == location) return *w;
  WeatherData *w = new WeatherData();
  w->location = location;
  s_weather.push_back(w);
  return *w;
}

bool updateWeather(WeatherData &w, uint32_t maxAgeMs) {
  if (w.valid && millis() - w.fetchedAt < maxAgeMs) return true;
  if (w.geoFailed && millis() - w.fetchedAt < 30UL * 60UL * 1000UL) return false;

  // --- Step 1: Geocoding (only once per city) ---
  if (!w.geocoded) {
    String q = w.location;
    q.trim();
    if (q.indexOf(',') != -1) q.replace(", ", "&");
    q.replace(" ", "+");

    // Only keep lat/lon: big cities return long lists (postcodes...)
    StaticJsonDocument<128> filter;
    filter["results"][0]["latitude"] = true;
    filter["results"][0]["longitude"] = true;
    DynamicJsonDocument geo(512);
    bool ok = httpsGetJson("https://geocoding-api.open-meteo.com/v1/search?name=" + q + "&count=1",
                           open_meteo_ca, geo, &filter);
    if (!ok || geo["results"].size() == 0) {
      Serial.printf("Geocoding failed for '%s'\n", w.location.c_str());
      w.geoFailed = ok; // "not found" is remembered, network errors are retried
      w.fetchedAt = millis();
      return false;
    }
    w.lat = geo["results"][0]["latitude"];
    w.lon = geo["results"][0]["longitude"];
    w.geocoded = true;
    w.geoFailed = false;
  }

  // --- Step 2: Forecast ---
  String url = "https://api.open-meteo.com/v1/forecast?latitude=" + String(w.lat, 4) + "&longitude=" + String(w.lon, 4);
  url += "&current=temperature_2m,weather_code,is_day";
  url += "&daily=weather_code,temperature_2m_max,temperature_2m_min";
  url += "&temperature_unit=celsius&timeformat=unixtime&forecast_days=4";

  DynamicJsonDocument doc(4096);
  if (!httpsGetJson(url, open_meteo_ca, doc) || !doc.containsKey("current") || !doc.containsKey("daily")) {
    Serial.printf("Forecast failed for '%s'\n", w.location.c_str());
    return false;
  }

  w.temp = doc["current"]["temperature_2m"].as<int>();
  w.code = doc["current"]["weather_code"].as<int>();
  JsonArray t = doc["daily"]["time"];
  w.days = min((int)t.size(), 4);
  for (int i = 0; i < w.days; i++) {
    w.dayTime[i] = doc["daily"]["time"][i].as<long>();
    w.dayCode[i] = doc["daily"]["weather_code"][i].as<int>();
    w.dayMax[i] = doc["daily"]["temperature_2m_max"][i].as<int>();
    w.dayMin[i] = doc["daily"]["temperature_2m_min"][i].as<int>();
  }
  w.valid = true;
  w.fetchedAt = millis();
  return true;
}

// =========================================================================
// DISPLAY (from the cache only: instant)
// =========================================================================
void displayWeather(const WeatherData &w) {
  String title = "Weather";
  for (size_t i = 0; i < weatherLocationList.size(); i++) {
    if (weatherLocationList[i] == w.location) {
      title += " " + String(i + 1) + "/" + String(weatherLocationList.size());
      break;
    }
  }

  tft.fillScreen(CAT_BG);
  drawHeader(title);
  drawFooter(PAGE_WEATHER);

  String name = asciiOnly(w.location);
  if (!w.valid) {
    tft.setTextDatum(MC_DATUM);
    tft.setFreeFont(FSS12);
    if (w.geoFailed) {
      tft.setTextColor(CAT_RED);
      tft.drawString("Location not found: " + name, SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2);
    } else {
      tft.setTextColor(CAT_MUTED);
      tft.drawString("Loading weather for " + name + "...", SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2);
    }
    return;
  }

  // --- Current weather ---
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(CAT_MUTED);
  tft.setFreeFont(FSSB12);
  tft.drawString(name, SCREEN_WIDTH / 2, HEADER_H + 20);

  drawWeatherIcon(150, 92, w.code, 56);

  String temp = String(w.temp);
  tft.setTextColor(CAT_TEXT);
  tft.setTextDatum(ML_DATUM);
  tft.setFreeFont(FSSB24);
  tft.drawString(temp + "C", 215, 95);
  int tempWidth = tft.textWidth(temp);
  tft.drawCircle(215 + tempWidth + 6, 82, 4, CAT_TEXT);

  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(CAT_ACCENT);
  tft.setFreeFont(FSSB9);
  String sub = getWeatherDescription(w.code);
  if (w.days > 0) sub += " (H:" + String(w.dayMax[0]) + "/L:" + String(w.dayMin[0]) + ")";
  tft.drawString(sub, SCREEN_WIDTH / 2, 150);

  // --- 3-day forecast ---
  tft.drawFastHLine(10, 164, SCREEN_WIDTH - 20, CAT_MUTED);
  int cardWidth = (SCREEN_WIDTH - 20) / 3;
  int startY = 178;
  for (int i = 1; i <= 3 && i < w.days; i++) {
    int centerX = 10 + (cardWidth * (i - 1)) + (cardWidth / 2);

    tft.setTextColor(CAT_TEXT);
    tft.setFreeFont(FSSB9);
    tft.setTextDatum(MC_DATUM);
    tft.drawString(getDayOfWeek(w.dayTime[i]), centerX, startY);

    drawWeatherIcon(centerX - 35, startY + 34, w.dayCode[i], 30);

    tft.setTextColor(CAT_MUTED);
    tft.drawString("/", centerX + 35, startY + 34);
    tft.setTextColor(CAT_WHITE);
    tft.setTextDatum(MR_DATUM);
    tft.drawString(String(w.dayMax[i]), centerX + 30, startY + 34);
    tft.setTextColor(CAT_GREY);
    tft.setTextDatum(ML_DATUM);
    tft.drawString(String(w.dayMin[i]), centerX + 40, startY + 34);
  }
}
