#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

// Helper functions
String HTTPSRequest(String url, const char* root_ca);
void to_upper(const char *str, char *out_str);
float truncateDecimal(float value);

// JSON GET (keeps only the fields of `filter` when given)
bool httpsGetJson(const String &url, const char *root_ca, JsonDocument &doc, const JsonDocument *filter = nullptr);

// Binary GET into a PSRAM buffer (free() it after use)
bool httpsGetBytes(const String &url, const char *root_ca, uint8_t **out, size_t *outLen, size_t maxLen = 200000);

// UTF-8 -> ASCII for the GFX fonts
String asciiOnly(const String &in);
