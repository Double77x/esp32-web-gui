#pragma once
#include <Arduino.h>

// Resistive touch: filtered reading + on-screen 4-point calibration,
// saved in LittleFS (/touch.json).

// Loads the saved calibration. Returns false if there is none.
bool touch_load();

// Shows 4 targets and computes the calibration (axis direction included).
// Gives up after 60 s without a tap. Returns true when saved.
bool touch_calibrate();

// New tap, in screen coordinates. Reported as soon as the finger is down
// (about 25 ms), once per press.
bool touch_getTap(int16_t &x, int16_t &y);

// Set by the web page (/calibrate_touch), handled by the main loop
extern volatile bool touchCalibrationRequested;
