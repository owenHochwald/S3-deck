// Hardware abstraction for the Waveshare ESP32-S3-LCD-1.47B.
// Pin values verified on-device; see CLAUDE.md before changing any of them.
#pragma once

#include <Arduino.h>
#include <Arduino_GFX_Library.h>
#include <Adafruit_NeoPixel.h>

// --- Pins (1.47B variant - NOT the same as the plain 1.47) ------------------
#define LCD_SCK   40
#define LCD_MOSI  45
#define LCD_MISO  -1
#define LCD_CS    42
#define LCD_DC    41
#define LCD_RST   39
#define LCD_BL    46   // 1.47B uses 46; the non-B board uses 48 (= I2C SDA here)

#define RGB_LED_PIN 38
#define BOOT_BTN    0    // active low

#define I2C_SDA   48
#define I2C_SCL   47
#define IMU_ADDR  0x6B   // QMI8658

#define SD_CLK  14
#define SD_CMD  15
#define SD_D0   16
#define SD_D1   18
#define SD_D2   17
#define SD_D3   21

// --- Panel geometry ---------------------------------------------------------
#define PANEL_W       172
#define PANEL_H       320
#define PANEL_COL_OFF 34

// --- Colours (RGB565) -------------------------------------------------------
#define C_BLACK   0x0000
#define C_WHITE   0xFFFF
#define C_RED     0xF800
#define C_GREEN   0x07E0
#define C_BLUE    0x001F
#define C_YELLOW  0xFFE0
#define C_CYAN    0x07FF
#define C_MAGENTA 0xF81F
#define C_GREY    0x8410
#define C_DKGREY  0x4208
#define C_DKBLUE  0x0010
#define C_ACCENT  0x05BF  // soft blue

// --- Terminal / phosphor theme ---------------------------------------------
#define C_PHOS      0x07E8  // bright phosphor green (primary text)
#define C_PHOS_MID  0x0480  // dimmed green (secondary text)
#define C_PHOS_DARK 0x01A0  // very dim green (rules, inactive segments)
#define C_AMBER     0xFD20  // amber highlight
#define C_ALERT     0xF9A0  // warning orange-red

// Draw target. This is a PSRAM-backed canvas, so drawing never flickers:
// render everything, then call gfxFlush() to push one clean frame.
extern Arduino_GFX *gfx;
extern Adafruit_NeoPixel led;

bool boardInit();
void gfxFlush();
void setBacklight(bool on);
void setLed(uint32_t rgb);

// Peripherals. Each returns false if unavailable; apps should degrade, not crash.
bool sdInit();
bool sdAvailable();
uint64_t sdSizeBytes();
bool imuPresent();

// Loop utilisation: fraction of wall time spent doing work rather than idling
// in loop()'s delay. Reported as 0-100. This is honest "loop load", not a
// FreeRTOS-wide CPU figure.
void loadBusyBegin();
void loadBusyEnd();
uint8_t cpuLoadPct();

// BOOT button: returns true once per press (debounced, edge-triggered).
bool buttonPressed();

// Text helpers using the built-in 6x8 font.
void drawCentered(const char *s, int16_t y, uint8_t size, uint16_t color);
void drawCenteredIn(const char *s, int16_t x, int16_t w, int16_t y, uint8_t size, uint16_t color);
