#include "board.h"
#include "config.h"

#include <Wire.h>
#include <SD_MMC.h>

// Physical panel. Hardware SPI - never Arduino_SWSPI, which silently bit-bangs
// into whatever pins you name and gives no indication anything is wrong.
static Arduino_DataBus *bus =
    new Arduino_ESP32SPI(LCD_DC, LCD_CS, LCD_SCK, LCD_MOSI, LCD_MISO, FSPI);

static Arduino_GFX *panel = new Arduino_ST7789(
    bus, LCD_RST, SCREEN_ROTATION, true /* IPS */,
    PANEL_W, PANEL_H,
    PANEL_COL_OFF, 0, PANEL_COL_OFF, 0);

// Full-screen framebuffer in PSRAM (172*320*2 = 110KB). We have 8MB, so this is
// free, and it buys us tear-free redraws.
Arduino_GFX *gfx = new Arduino_Canvas(PANEL_W, PANEL_H, panel);

Adafruit_NeoPixel led(1, RGB_LED_PIN, NEO_GRB + NEO_KHZ800);

static bool s_sdOk = false;
static bool s_imuOk = false;

void gfxFlush() {
  static_cast<Arduino_Canvas *>(gfx)->flush();
}

void setBacklight(bool on) {
  digitalWrite(LCD_BL, on ? HIGH : LOW);
}

void setLed(uint32_t rgb) {
  led.setPixelColor(0, rgb);
  led.show();
}

bool boardInit() {
  pinMode(LCD_BL, OUTPUT);
  setBacklight(false);  // stay dark until the first frame is ready

  pinMode(BOOT_BTN, INPUT_PULLUP);

  led.begin();
  led.setBrightness(35);  // full brightness is genuinely painful to look at
  setLed(0x00FF00);       // phosphor green

  if (!gfx->begin()) {
    Serial.println("[board] gfx->begin() FAILED");
    return false;
  }
  gfx->fillScreen(C_BLACK);
  gfxFlush();
  setBacklight(true);

  // IMU lives on this bus. Presence also confirms we're on the "B" variant.
  Wire.begin(I2C_SDA, I2C_SCL, 100000);
  Wire.beginTransmission(IMU_ADDR);
  s_imuOk = (Wire.endTransmission() == 0);
  Serial.printf("[board] IMU @0x%02X: %s\n", IMU_ADDR, s_imuOk ? "found" : "absent");

  return true;
}

bool sdInit() {
  // 4-bit SDMMC is fastest but fussy about wiring/cards; fall back to 1-bit,
  // then to a slower clock, before declaring the slot empty.
  struct Attempt { bool oneBit; int freqKhz; const char *label; };
  static const Attempt kAttempts[] = {
      {false, SDMMC_FREQ_HIGHSPEED, "4-bit @40MHz"},
      {false, SDMMC_FREQ_DEFAULT,   "4-bit @20MHz"},
      {true,  SDMMC_FREQ_DEFAULT,   "1-bit @20MHz"},
      {true,  SDMMC_FREQ_PROBING,   "1-bit @400kHz"},
  };

  s_sdOk = false;
  for (const auto &a : kAttempts) {
    SD_MMC.end();
    SD_MMC.setPins(SD_CLK, SD_CMD, SD_D0, SD_D1, SD_D2, SD_D3);
    if (SD_MMC.begin("/sdcard", a.oneBit, false /* format_if_fail */, a.freqKhz)) {
      Serial.printf("[board] SD mounted via %s\n", a.label);
      s_sdOk = true;
      break;
    }
    Serial.printf("[board] SD attempt %s failed\n", a.label);
  }

  if (!s_sdOk) {
    SD_MMC.end();
    Serial.println("[board] SD unavailable (card absent, unseated, or not FAT32)");
    return false;
  }
  Serial.printf("[board] SD mounted, %llu MB total, %llu MB used\n",
                SD_MMC.totalBytes() / (1024ULL * 1024ULL),
                SD_MMC.usedBytes() / (1024ULL * 1024ULL));
  return true;
}

bool sdAvailable() { return s_sdOk; }
uint64_t sdSizeBytes() { return s_sdOk ? SD_MMC.totalBytes() : 0; }
bool imuPresent() { return s_imuOk; }

bool buttonPressed() {
  static bool wasDown = false;
  static uint32_t lastChange = 0;

  bool isDown = (digitalRead(BOOT_BTN) == LOW);
  uint32_t now = millis();

  if (isDown != wasDown && (now - lastChange) > 40) {  // debounce
    lastChange = now;
    wasDown = isDown;
    if (isDown) return true;  // fire on press, not release
  }
  return false;
}

void drawCenteredIn(const char *s, int16_t x, int16_t w, int16_t y,
                    uint8_t size, uint16_t color) {
  int16_t textW = (int16_t)strlen(s) * 6 * size;
  gfx->setTextSize(size);
  gfx->setTextColor(color);
  gfx->setCursor(x + (w - textW) / 2, y);
  gfx->print(s);
}

void drawCentered(const char *s, int16_t y, uint8_t size, uint16_t color) {
  drawCenteredIn(s, 0, gfx->width(), y, size, color);
}

// --- Loop utilisation --------------------------------------------------------
static uint32_t s_busyUs = 0;
static uint32_t s_windowStartUs = 0;
static uint32_t s_frameStartUs = 0;
static uint8_t s_loadPct = 0;

void loadBusyBegin() { s_frameStartUs = micros(); }

void loadBusyEnd() {
  uint32_t now = micros();
  s_busyUs += (now - s_frameStartUs);
  if (s_windowStartUs == 0) s_windowStartUs = now;

  uint32_t elapsed = now - s_windowStartUs;
  if (elapsed >= 1000000UL) {  // recompute once per second
    uint32_t pct = (uint64_t)s_busyUs * 100ULL / elapsed;
    s_loadPct = pct > 100 ? 100 : (uint8_t)pct;
    s_busyUs = 0;
    s_windowStartUs = now;
  }
}

uint8_t cpuLoadPct() { return s_loadPct; }
