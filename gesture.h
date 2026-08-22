// IMU gesture detection - double-tap to switch apps without reaching for BOOT.
#pragma once

#include <Arduino.h>

// Call every loop. Returns true once per detected double-tap.
bool gestureDoubleTap();

// True while the board has been held still long enough to idle out.
bool gestureIsIdle(uint32_t idleMs);

// Reset the idle timer (any deliberate interaction should call this).
void gestureNudge();
