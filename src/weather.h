#pragma once
#include <Arduino.h>

// Weather of one city (cache entry, filled by the background updater)
struct WeatherData {
  String location;
  bool geocoded = false, geoFailed = false;
  float lat = 0, lon = 0;
  bool valid = false;
  int temp = 0, code = 0;
  int days = 0;
  time_t dayTime[4] = {0};
  int dayCode[4] = {0}, dayMax[4] = {0}, dayMin[4] = {0};
  uint32_t fetchedAt = 0;
  uint32_t version = 0;   // incremented on every update (screen refresh)
};

WeatherData &getWeather(const String &location);            // lock dataMutex
bool updateWeather(WeatherData &w, uint32_t maxAgeMs);       // network, on a copy
void displayWeather(const WeatherData &w);                   // draw from cache

String getWeatherDescription(int code);
String getDayOfWeek(time_t unixtime);
void drawWeatherIcon(int x, int y, int code, int size, bool isNight = false);
