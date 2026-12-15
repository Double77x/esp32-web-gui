#pragma once
#include "globals.h"

// Function prototypes
uint16_t color_from_hex(uint32_t hex);
void init_colors();
void drawHeader(String title);
void updateHeaderIP(); // <-- NEW FUNCTION
void drawFooter(Page page);
// Padlock (left of the header). Tap it to pause / resume the rotation.
#define LOCK_ICON_W 34
void drawLockIcon();

// Chip usage in %, in the footer next to "< prev"
void drawCpuUsage(Page page);

// Small HH:MM clock in the header (left of the IP). False if time not synced.
bool drawClock();
void drawStatusMessage(const String& msg, uint16_t color);
