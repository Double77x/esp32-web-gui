#include "power.h"
#include "config.h"
#include "globals.h"
#include "drawing.h"
#include <WiFi.h>
#include <esp_sleep.h>
#include <driver/gpio.h>
#include <driver/rtc_io.h>

static volatile bool s_buttonPressed = false;

static void IRAM_ATTR onButton() {
  s_buttonPressed = true;
}

void power_init() {
  // Undo the holds set before sleeping so the pins can be driven again
  gpio_hold_dis((gpio_num_t)LCD_BACKLIGHT);
  gpio_deep_sleep_hold_dis();
  rtc_gpio_deinit((gpio_num_t)SLEEP_BUTTON_PIN);

  pinMode(SLEEP_BUTTON_PIN, INPUT_PULLUP);

  if (esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0) {
    Serial.println("Woken up by the BOOT button.");
    // Wait for release, otherwise the same press would put it back to sleep
    uint32_t start = millis();
    while (digitalRead(SLEEP_BUTTON_PIN) == LOW && millis() - start < 5000) delay(10);
    delay(50);
  }

  // Latch presses even while the loop is busy fetching data
  attachInterrupt(digitalPinToInterrupt(SLEEP_BUTTON_PIN), onButton, FALLING);
}

void power_check_button() {
  if (!s_buttonPressed) return;
  delay(30); // debounce
  s_buttonPressed = false;
  power_enter_deep_sleep();
}

void power_enter_deep_sleep() {
  Serial.println("Entering deep sleep. Press BOOT to wake up.");

  drawStatusMessage("Sleeping... press BOOT to wake", CAT_ACCENT);
  delay(1200);

  // Make sure the button is released before arming the wake-up
  detachInterrupt(digitalPinToInterrupt(SLEEP_BUTTON_PIN));
  while (digitalRead(SLEEP_BUTTON_PIN) == LOW) delay(10);
  delay(50);

  server.end();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);

  // Screen off and keep the backlight pin LOW during sleep
  tft.sleep();
  digitalWrite(LCD_BACKLIGHT, LOW);
  gpio_hold_en((gpio_num_t)LCD_BACKLIGHT);
  gpio_deep_sleep_hold_en();

  // Wake up when BOOT (GPIO0) is pulled LOW
  rtc_gpio_pullup_en((gpio_num_t)SLEEP_BUTTON_PIN);
  rtc_gpio_pulldown_dis((gpio_num_t)SLEEP_BUTTON_PIN);
  esp_sleep_enable_ext0_wakeup((gpio_num_t)SLEEP_BUTTON_PIN, 0);

  Serial.flush();
  esp_deep_sleep_start();
}
