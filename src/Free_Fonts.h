#pragma once
// Free fonts used by the UI (Adafruit GFX format, compiled once in display.cpp).
// Names kept compatible with the TFT_eSPI "Free_Fonts.h" shorthand.
#include <Arduino_GFX_Library.h>

extern const GFXfont FreeSans9pt7b;
extern const GFXfont FreeSans12pt7b;
extern const GFXfont FreeSansBold9pt7b;
extern const GFXfont FreeSansBold12pt7b;
extern const GFXfont FreeSansBold18pt7b;
extern const GFXfont FreeSansBold24pt7b;

#define FSS9   (&FreeSans9pt7b)
#define FSS12  (&FreeSans12pt7b)
#define FSSB9  (&FreeSansBold9pt7b)
#define FSSB12 (&FreeSansBold12pt7b)
#define FSSB18 (&FreeSansBold18pt7b)
#define FSSB24 (&FreeSansBold24pt7b)
