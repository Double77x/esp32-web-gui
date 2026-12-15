#pragma once

// Include main library headers for type definitions
#include "display.h"     // TFT_eSPI-like wrapper over Arduino_GFX
#include <XPT2046_Touchscreen.h>
#include <ESPAsyncWebServer.h>
#include <vector>        // For lists
#include <Arduino.h>     // For String

// ==========
// Enum Definitions
// ==========
enum Page { PAGE_STOCKS, PAGE_WEATHER, PAGE_OVERVIEW };

// ==========
// Hardware Objects
// ==========
extern Display tft;
extern XPT2046_Touchscreen ts;
extern AsyncWebServer server;

// ==========
// Global State
// ==========
extern Page currentPage;
extern bool needsRedraw;
extern int cpuUsage; // chip load in %, average of both cores (-1 = not measured yet)
// Performance figures, served as JSON by /perf
struct PerfStats {
  volatile uint32_t frames, drawMs, flushMs; // last frame: drawing / sending to the LCD
  volatile uint32_t maxLoopMs;               // longest main loop pass since the last /perf
};
extern PerfStats perf;
extern bool pageLocked; // padlock in the header: true = auto-rotation paused
extern String lastTicker; // For one-off fetch
extern String lastWeatherLocation; // For one-off fetch

extern bool inputUpdated; // One-off stock fetch
extern bool weatherInputUpdated; // One-off weather fetch
extern char upperString[100];

// ==========
// Network State
// ==========
extern String currentSsid;
extern String currentPass;

// Requests coming from the web server. The async web server runs in its
// own task: it must never block or draw on the screen, so it only sets
// these flags and the main loop does the work.
extern volatile bool wifiConnectRequested;
extern String pendingSsid;
extern String pendingPass;
extern volatile bool otaInProgress;
extern volatile bool rebootRequested;

// ==========
// Rotation Lists & State
// ==========
extern std::vector<String> stockTickerList;
extern std::vector<String> weatherLocationList;
extern int currentStockIndex;
extern int currentLocIndex;
extern unsigned long rotationInterval;

// ==========
// Global Colors
// ==========
// UI Basics
extern uint16_t CAT_BG;      // Background
extern uint16_t CAT_TEXT;    // Main Text
extern uint16_t CAT_MUTED;   // Secondary/Dim Text
extern uint16_t CAT_ACCENT;  // Highlights
extern uint16_t CAT_SURFACE; // Card backgrounds/Headers

// Indicators
extern uint16_t CAT_GREEN;   // Positive/Go
extern uint16_t CAT_RED;     // Negative/Stop
extern uint16_t CAT_YELLOW;  // Sun/Lightning/Warnings
extern uint16_t CAT_BLUE;    // Rain/Water
extern uint16_t CAT_WHITE;   // Pure White (High Contrast)
extern uint16_t CAT_GREY;    // Neutral/Clouds