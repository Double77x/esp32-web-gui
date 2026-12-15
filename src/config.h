#pragma once
#include <Arduino.h> // Include for PROGMEM

// =========================================================================
// BOARD: Guition JC4827W543 (ESP32-S3, NV3041A 480x272 QSPI, XPT2046)
// =========================================================================
// LCD (QSPI bus)
#define LCD_QSPI_CS   45
#define LCD_QSPI_SCK  47
#define LCD_QSPI_D0   21
#define LCD_QSPI_D1   48
#define LCD_QSPI_D2   40
#define LCD_QSPI_D3   39
#define LCD_BACKLIGHT  1

// BOOT button (GPIO0): toggles deep sleep (see power.cpp)
#define SLEEP_BUTTON_PIN 0
#define SLEEP_BUTTON_ENABLED 1   // set to 0 to disable the deep-sleep button

// Resistive touch (XPT2046 on its own SPI bus)
#define TOUCH_SPI_SCLK 12
#define TOUCH_SPI_MISO 13
#define TOUCH_SPI_MOSI 11
#define TOUCH_CS       38
#define TOUCH_IRQ       3

// =========================================================================
// TOUCH: default values, replaced by the on-screen calibration if you run it
// (http://<ip>/calibrate_touch)
// =========================================================================
// The touch panel of this board is turned by 90 deg vs the LCD:
// horizontal position = raw Y reversed, vertical position = raw X reversed.
#define TOUCH_SWAP_XY  1   // raw X and raw Y are exchanged
#define TOUCH_INVERT_X 1   // screen horizontal axis reversed
#define TOUCH_INVERT_Y 1   // screen vertical axis reversed
// Raw range along the screen's horizontal (X) and vertical (Y) axes
#define TOUCH_X_MIN 300
#define TOUCH_X_MAX 3800
#define TOUCH_Y_MIN 300
#define TOUCH_Y_MAX 3800

// =========================================================================
// WIFI & WEB
// =========================================================================
// Lower TX power: many ESP32-S3 boards fail to associate (timeout) at full
// power when the USB supply is weak. 8.5 dBm is plenty for a home network.
#define WIFI_TX_POWER WIFI_POWER_19_5dBm

// =========================================================================
// (web)
// =========================================================================
#define ALLOW_INSECURE_TEST 0

extern const char* PARAM_INPUT; // This is now unused, but we'll leave it

// =========================================================================
// CLOCK (POSIX time zone string). France/Paris, summer time handled:
// see https://github.com/nayarsystems/posix_tz_db for other cities.
// =========================================================================
#define TIMEZONE "CET-1CEST,M3.5.0,M10.5.0/3"

// =========================================================================
// SCREEN & UI
// =========================================================================
#define SCREEN_WIDTH 480
#define SCREEN_HEIGHT 272
#define FONT_SIZE 2
#define HEADER_H 32
#define FOOTER_H 28
#define USE_FREE_FONTS 1

// =========================================================================
// WEB HTML & CERTIFICATES (Declarations ONLY)
// =========================================================================
extern const char index_html[] PROGMEM;
extern const char test_root_ca[] PROGMEM;
extern const char open_meteo_ca[] PROGMEM;
extern const char yahoo_ca[] PROGMEM;