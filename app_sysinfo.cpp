// System monitor - chip, memory, network and storage telemetry.
#include "apps.h"
#include "ui.h"

#include <WiFi.h>

class SysInfo : public App {
 public:
  const char *name() const override { return "SYS"; }

  void onEnter() override { last_ = 0; }

  bool render() override {
    uint32_t now = millis();
    if (last_ != 0 && (now - last_) < 500) return false;  // 2fps is plenty here
    last_ = now;

    gfx->fillScreen(C_BLACK);

    tPrint(8, 6, 1, C_PHOS_MID, "root@esp32-s3");
    tPrint(8 + 13 * 6, 6, 1, C_PHOS_DARK, ":~$ sysinfo");
    tRule(20, C_PHOS_DARK);

    char v[24];
    int16_t y = 30;

    tPrint(8, y, 2, C_AMBER, "CHIP"); y += 24;
    snprintf(v, sizeof(v), "%dMHz", (int)getCpuFrequencyMhz());
    tField(8, y, 2, "FREQ", v, C_PHOS_MID); y += 22;
    snprintf(v, sizeof(v), "%d", ESP.getChipCores());
    tField(8, y, 2, "CORE", v, C_PHOS_MID); y += 22;
    snprintf(v, sizeof(v), "%uMB", (unsigned)(ESP.getFlashChipSize() / (1024 * 1024)));
    tField(8, y, 2, "FLSH", v, C_PHOS_MID); y += 28;

    tPrint(8, y, 2, C_AMBER, "MEMORY"); y += 24;
    snprintf(v, sizeof(v), "%uKB", (unsigned)(ESP.getFreeHeap() / 1024));
    tField(8, y, 2, "HEAP", v, C_PHOS_MID); y += 22;
    snprintf(v, sizeof(v), "%uKB", (unsigned)(ESP.getFreePsram() / 1024));
    tField(8, y, 2, "PSRM", v, C_PHOS_MID); y += 22;

    // Heap usage bar relative to the largest heap we've seen this boot.
    if (ESP.getFreeHeap() > peakHeap_) peakHeap_ = ESP.getFreeHeap();
    float used = 1.0f - (float)ESP.getFreeHeap() / (float)peakHeap_;
    tBar(8, y, gfx->width() - 16, 7, used, C_PHOS, C_PHOS_DARK); y += 24;

    tPrint(8, y, 2, C_AMBER, "PERIPH"); y += 24;
    tField(8, y, 2, "IMU ", imuPresent() ? "OK" : "NONE",
           imuPresent() ? C_PHOS : C_PHOS_DARK); y += 22;
    if (sdAvailable()) {
      snprintf(v, sizeof(v), "%uMB", (unsigned)(sdSizeBytes() / (1024ULL * 1024ULL)));
      tField(8, y, 2, "SD  ", v, C_PHOS);
    } else {
      tField(8, y, 2, "SD  ", "NONE", C_PHOS_DARK);
    }
    y += 22;
    tField(8, y, 2, "NET ", WiFi.status() == WL_CONNECTED ? "UP" : "DOWN",
           WiFi.status() == WL_CONNECTED ? C_PHOS : C_ALERT);

    tCorners(C_PHOS_DARK);
    tScanlines();
    return true;
  }

 private:
  uint32_t last_ = 0;
  uint32_t peakHeap_ = 1;
};

App *makeSysInfo() { return new SysInfo(); }
