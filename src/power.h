#pragma once
// Deep sleep toggled by the BOOT button (GPIO0) of the JC4827W543.
//  - press BOOT while running  -> screen off, WiFi off, deep sleep
//  - press BOOT while sleeping -> the board wakes up and boots normally

// Call at the very start of setup(): releases the pin holds used during
// sleep and waits for the BOOT button to be released after a wake-up.
void power_init();

// Call from loop(): enters deep sleep when the BOOT button is pressed.
void power_check_button();

// Shows a message, turns everything off and enters deep sleep (never returns).
void power_enter_deep_sleep();
