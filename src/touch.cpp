#include "touch.h"
#include "globals.h"
#include "config.h"
#include "drawing.h"
#include "Free_Fonts.h"
#include "persistence.h"
#include <ArduinoJson.h>
#include <algorithm>

volatile bool touchCalibrationRequested = false;

// Raw value seen at each edge of the screen. left > right (or top > bottom)
// simply means that the axis is reversed.
struct TouchCal {
  bool swapXY;
  float left, right, top, bottom;
};

static TouchCal s_cal = {
  TOUCH_SWAP_XY,
  TOUCH_INVERT_X ? TOUCH_X_MAX : TOUCH_X_MIN, TOUCH_INVERT_X ? TOUCH_X_MIN : TOUCH_X_MAX,
  TOUCH_INVERT_Y ? TOUCH_Y_MAX : TOUCH_Y_MIN, TOUCH_INVERT_Y ? TOUCH_Y_MIN : TOUCH_Y_MAX,
};

// Waits for the end of the tap and returns the median of its samples: the
// first and last contact points of a resistive panel are unreliable.
static bool readRawTap(int &rx, int &ry) {
  if (!ts.touched()) return false;

  static int16_t xs[64], ys[64];
  int n = 0;
  uint32_t start = millis(), lastContact = start;
  while (millis() - lastContact < 40 && millis() - start < 1500) {
    if (ts.touched()) {
      lastContact = millis();
      TS_Point p = ts.getPoint();
      if (n < 64) { xs[n] = p.x; ys[n] = p.y; n++; }
    }
    delay(5);
  }
  if (n < 3) return false; // noise
  std::sort(xs, xs + n);
  std::sort(ys, ys + n);
  rx = xs[n / 2];
  ry = ys[n / 2];
  return true;
}

bool touch_getTap(int16_t &x, int16_t &y) {
  static bool held = false;         // finger still down after a reported tap
  static uint32_t lastContact = 0;

  if (!ts.touched()) {
    if (held && millis() - lastContact > 80) held = false; // ignore bounces
    return false;
  }
  lastContact = millis();
  if (held) return false;

  // Median of a few samples, without the unreliable first contact
  int16_t xs[5], ys[5];
  delay(6);
  for (int i = 0; i < 5; i++) {
    if (!ts.touched()) return false; // too short: noise
    TS_Point p = ts.getPoint();
    xs[i] = p.x;
    ys[i] = p.y;
    delay(4);
  }
  std::sort(xs, xs + 5);
  std::sort(ys, ys + 5);
  int rx = xs[2], ry = ys[2];
  held = true;
  lastContact = millis();

  float a = s_cal.swapXY ? ry : rx;
  float b = s_cal.swapXY ? rx : ry;
  float fx = (a - s_cal.left) * (SCREEN_WIDTH - 1) / (s_cal.right - s_cal.left);
  float fy = (b - s_cal.top) * (SCREEN_HEIGHT - 1) / (s_cal.bottom - s_cal.top);
  x = (int16_t)constrain(fx, 0.0f, (float)(SCREEN_WIDTH - 1));
  y = (int16_t)constrain(fy, 0.0f, (float)(SCREEN_HEIGHT - 1));
  Serial.printf("Tap raw=(%d,%d) -> x=%d y=%d\n", rx, ry, x, y);
  return true;
}

bool touch_load() {
  String data = readFile("/touch.json");
  StaticJsonDocument<256> doc;
  if (data.length() == 0 || deserializeJson(doc, data)) return false;
  TouchCal c = { doc["swap"] | false, doc["l"] | 0.0f, doc["r"] | 0.0f, doc["t"] | 0.0f, doc["b"] | 0.0f };
  if (fabsf(c.right - c.left) < 1000 || fabsf(c.bottom - c.top) < 1000) return false;
  s_cal = c;
  Serial.println("Loaded touch calibration.");
  return true;
}

static void drawTarget(int x, int y, int step, const char *msg) {
  tft.fillScreen(CAT_BG);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(CAT_TEXT);
  tft.setFreeFont(FSSB12);
  tft.drawString("Touch calibration " + String(step) + "/4", SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2 - 16);
  tft.setTextColor(CAT_MUTED);
  tft.setFreeFont(FSS9);
  tft.drawString(msg, SCREEN_WIDTH / 2, SCREEN_HEIGHT / 2 + 16);
  tft.drawCircle(x, y, 14, CAT_ACCENT);
  tft.drawLine(x - 20, y, x + 20, y, CAT_ACCENT);
  tft.drawLine(x, y - 20, x, y + 20, CAT_ACCENT);
  tft.flush();
}

bool touch_calibrate() {
  const int M = 30; // distance of the targets from the edges
  const int tx[4] = {M, SCREEN_WIDTH - 1 - M, M, SCREEN_WIDTH - 1 - M};
  const int ty[4] = {M, M, SCREEN_HEIGHT - 1 - M, SCREEN_HEIGHT - 1 - M};
  const char *msg = "Tap the center of the target";

  for (;;) {
    int rx[4], ry[4];
    for (int i = 0; i < 4; i++) {
      drawTarget(tx[i], ty[i], i + 1, msg);
      uint32_t start = millis();
      while (!readRawTap(rx[i], ry[i])) {
        if (millis() - start > 60000) {
          Serial.println("Touch calibration: no tap, skipped.");
          return false;
        }
        delay(10);
      }
      Serial.printf("Calibration %d: raw=(%d,%d)\n", i + 1, rx[i], ry[i]);
      delay(300);
    }

    // Targets: 0 = top-left, 1 = top-right, 2 = bottom-left, 3 = bottom-right
    TouchCal c;
    int moveX = abs((rx[1] + rx[3]) - (rx[0] + rx[2]));
    int moveY = abs((ry[1] + ry[3]) - (ry[0] + ry[2]));
    c.swapXY = moveY > moveX;
    const int *h = c.swapXY ? ry : rx;
    const int *v = c.swapXY ? rx : ry;
    float l = (h[0] + h[2]) / 2.0f, r = (h[1] + h[3]) / 2.0f;
    float t = (v[0] + v[1]) / 2.0f, b = (v[2] + v[3]) / 2.0f;

    // Both taps of a side must agree, and the sides must be far apart
    bool ok = fabsf(r - l) > 1500 && fabsf(b - t) > 1200 &&
              abs(h[0] - h[2]) < 500 && abs(h[1] - h[3]) < 500 &&
              abs(v[0] - v[1]) < 500 && abs(v[2] - v[3]) < 500;
    if (!ok) {
      Serial.println("Touch calibration: inconsistent taps, again.");
      msg = "Not precise enough, let's try again";
      continue;
    }

    // Extrapolate from the targets to the screen edges
    float kx = (r - l) / (tx[1] - tx[0]), ky = (b - t) / (ty[2] - ty[0]);
    c.left = l - kx * M;
    c.right = r + kx * M;
    c.top = t - ky * M;
    c.bottom = b + ky * M;
    s_cal = c;

    StaticJsonDocument<256> doc;
    doc["swap"] = c.swapXY;
    doc["l"] = c.left; doc["r"] = c.right; doc["t"] = c.top; doc["b"] = c.bottom;
    String json;
    serializeJson(doc, json);
    writeFile("/touch.json", json);
    Serial.println("Touch calibration saved: " + json);
    return true;
  }
}
