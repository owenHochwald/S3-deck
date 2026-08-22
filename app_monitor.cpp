// MONITOR - dense telemetry dashboard. Auto-pages through three sections so
// every value stays readable at text size 2 instead of being crammed in at 1.
#include "apps.h"
#include "ui.h"
#include "imu.h"

#include <WiFi.h>
#include <SD_MMC.h>
#include <esp_system.h>

static const uint32_t kPageMs = 5000;
static const int kPages = 3;

class Monitor : public App {
 public:
  const char *name() const override { return "MON"; }

  void onEnter() override { last_ = 0; pageStart_ = millis(); page_ = 0; }

  bool render() override {
    uint32_t now = millis();

    if (now - pageStart_ > kPageMs) {
      pageStart_ = now;
      page_ = (page_ + 1) % kPages;
    }
    if (last_ != 0 && (now - last_) < 250) return false;  // 4fps
    last_ = now;

    refreshNet();

    gfx->fillScreen(C_BLACK);
    tPrint(8, 6, 1, C_PHOS_MID, "root@esp32-s3");
    tPrint(8 + 13 * 6, 6, 1, C_PHOS_DARK, ":~$ monitor");
    tRule(20, C_PHOS_DARK);

    switch (page_) {
      case 0: pageNet(); break;
      case 1: pageSys(); break;
      default: pageSensors(); break;
    }

    // Page indicator: one segment per page, plus a dwell bar.
    int16_t segW = 18;
    for (int i = 0; i < kPages; i++) {
      gfx->fillRect(8 + i * (segW + 4), 296, segW, 4,
                    i == page_ ? C_PHOS : C_PHOS_DARK);
    }
    tBar(8, 306, gfx->width() - 16, 4,
         (float)(now - pageStart_) / (float)kPageMs, C_PHOS_DARK, C_BLACK);

    tCorners(C_PHOS_DARK);
    tScanlines();
    return true;
  }

 private:
  uint32_t last_ = 0, pageStart_ = 0;
  int page_ = 0;

  uint32_t netStamp_ = 0;
  bool online_ = false;
  char ip_[20] = "-", ssid_[24] = "-", mac_[20] = "-", gw_[20] = "-";
  int rssi_ = 0, chan_ = 0;

  // Cached: hitting the WiFi stack every frame stalls the render loop.
  void refreshNet() {
    uint32_t now = millis();
    if (netStamp_ != 0 && (now - netStamp_) < 1000) return;
    netStamp_ = now;

    online_ = (WiFi.status() == WL_CONNECTED);
    snprintf(mac_, sizeof(mac_), "%s", WiFi.macAddress().c_str());
    if (online_) {
      IPAddress a = WiFi.localIP(), g = WiFi.gatewayIP();
      snprintf(ip_, sizeof(ip_), "%u.%u.%u.%u", a[0], a[1], a[2], a[3]);
      snprintf(gw_, sizeof(gw_), "%u.%u.%u.%u", g[0], g[1], g[2], g[3]);
      snprintf(ssid_, sizeof(ssid_), "%s", WiFi.SSID().c_str());
      rssi_ = WiFi.RSSI();
      chan_ = WiFi.channel();
    } else {
      snprintf(ip_, sizeof(ip_), "-");
      snprintf(gw_, sizeof(gw_), "-");
      snprintf(ssid_, sizeof(ssid_), "-");
      rssi_ = 0;
      chan_ = 0;
    }
  }

  void title(const char *t) { tPrint(8, 30, 2, C_AMBER, "%s", t); }

  void pageNet() {
    title("NETWORK");
    char v[24];
    int16_t y = 58;

    tFieldFit(8, y, 2, "NET", online_ ? "ONLINE" : "DOWN",
              online_ ? C_PHOS : C_ALERT); y += 26;
    tPrint(8, y, 1, C_PHOS_DARK, "SSID"); y += 12;
    tPrint(8, y, 2, C_PHOS_MID, "%s", ssid_); y += 26;
    tPrint(8, y, 1, C_PHOS_DARK, "IPV4"); y += 12;
    tPrint(8, y, 2, C_PHOS, "%s", ip_); y += 26;
    tPrint(8, y, 1, C_PHOS_DARK, "GATEWAY"); y += 12;
    tPrint(8, y, 2, C_PHOS_MID, "%s", gw_); y += 26;

    snprintf(v, sizeof(v), "%d dBm", rssi_);
    tFieldFit(8, y, 2, "RSSI", v, rssiColor()); y += 22;

    // Signal strength bar: -90dBm floor, -30dBm ceiling.
    float q = (rssi_ + 90) / 60.0f;
    if (q < 0) q = 0;
    if (q > 1) q = 1;
    tBar(8, y, gfx->width() - 16, 6, q, rssiColor(), C_PHOS_DARK); y += 20;

    snprintf(v, sizeof(v), "%d", chan_);
    tFieldFit(8, y, 2, "CH", v, C_PHOS_MID); y += 22;
    tPrint(8, y, 1, C_PHOS_DARK, "MAC %s", mac_);
  }

  uint16_t loadColor() const {
    uint8_t l = cpuLoadPct();
    if (l < 50) return C_PHOS;
    if (l < 80) return C_AMBER;
    return C_ALERT;
  }

  uint16_t rssiColor() const {
    if (!online_) return C_PHOS_DARK;
    if (rssi_ > -60) return C_PHOS;
    if (rssi_ > -75) return C_AMBER;
    return C_ALERT;
  }

  void pageSys() {
    title("SYSTEM");
    char v[24];
    int16_t y = 58;

    // Short tags only: "[UPTM] 00:12:34" is 15 chars and overflows at size 2.
    snprintf(v, sizeof(v), "%dMHz", (int)getCpuFrequencyMhz());
    tFieldFit(8, y, 2, "CPU", v, C_PHOS_MID); y += 22;
    snprintf(v, sizeof(v), "%.1fC", temperatureRead());
    tFieldFit(8, y, 2, "TMP", v, C_PHOS_MID); y += 22;

    snprintf(v, sizeof(v), "%u%%", cpuLoadPct());
    tFieldFit(8, y, 2, "LOAD", v, loadColor()); y += 20;
    tBar(8, y, gfx->width() - 16, 6, cpuLoadPct() / 100.0f, loadColor(), C_PHOS_DARK);
    y += 20;

    uint32_t up = millis() / 1000;
    snprintf(v, sizeof(v), "%02lu:%02lu:%02lu", (unsigned long)(up / 3600),
             (unsigned long)((up / 60) % 60), (unsigned long)(up % 60));
    y = tStat(8, y, "UPTIME", v, 2, C_PHOS_MID) + 2;

    snprintf(v, sizeof(v), "%u/%uKB", (unsigned)(ESP.getFreeHeap() / 1024),
             (unsigned)(ESP.getHeapSize() / 1024));
    y = tStat(8, y, "HEAP FREE", v, 2, C_PHOS);
    tBar(8, y, gfx->width() - 16, 6,
         1.0f - (float)ESP.getFreeHeap() / (float)ESP.getHeapSize(),
         C_PHOS, C_PHOS_DARK); y += 18;

    snprintf(v, sizeof(v), "%u/%uKB", (unsigned)(ESP.getFreePsram() / 1024),
             (unsigned)(ESP.getPsramSize() / 1024));
    y = tStat(8, y, "PSRAM FREE", v, 2, C_PHOS);
    tBar(8, y, gfx->width() - 16, 6,
         ESP.getPsramSize() ? 1.0f - (float)ESP.getFreePsram() / (float)ESP.getPsramSize() : 0,
         C_PHOS, C_PHOS_DARK); y += 20;

    if (sdAvailable()) {
      snprintf(v, sizeof(v), "%uMB", (unsigned)(sdSizeBytes() / (1024ULL * 1024ULL)));
      tFieldFit(8, y, 2, "SD", v, C_PHOS);
    } else {
      tFieldFit(8, y, 2, "SD", "NO CARD", C_PHOS_DARK);
    }
  }

  void pageSensors() {
    title("SENSORS");
    ImuSample s;
    if (!imuRead(s)) {
      tPrint(8, 70, 2, C_ALERT, "IMU OFFLINE");
      return;
    }

    char v[24];
    int16_t y = 58;

    tPrint(8, y, 1, C_PHOS_DARK, "ACCEL g"); y += 14;
    snprintf(v, sizeof(v), "%+.2f", s.ax); tFieldFit(8, y, 2, "X", v, C_PHOS_MID); y += 20;
    snprintf(v, sizeof(v), "%+.2f", s.ay); tFieldFit(8, y, 2, "Y", v, C_PHOS_MID); y += 20;
    snprintf(v, sizeof(v), "%+.2f", s.az); tFieldFit(8, y, 2, "Z", v, C_PHOS_MID); y += 24;

    tPrint(8, y, 1, C_PHOS_DARK, "GYRO deg/s"); y += 14;
    snprintf(v, sizeof(v), "%+.0f", s.gx); tFieldFit(8, y, 2, "X", v, C_PHOS_MID); y += 20;
    snprintf(v, sizeof(v), "%+.0f", s.gy); tFieldFit(8, y, 2, "Y", v, C_PHOS_MID); y += 20;
    snprintf(v, sizeof(v), "%+.0f", s.gz); tFieldFit(8, y, 2, "Z", v, C_PHOS_MID); y += 24;

    float pitch, roll;
    imuTilt(s, pitch, roll);
    snprintf(v, sizeof(v), "%+.0f", pitch); tFieldFit(8, y, 2, "PTCH", v, C_PHOS); y += 20;
    snprintf(v, sizeof(v), "%+.0f", roll);  tFieldFit(8, y, 2, "ROLL", v, C_PHOS); y += 20;
    snprintf(v, sizeof(v), "%.1fC", s.tempC); tFieldFit(8, y, 2, "TEMP", v, C_PHOS_MID);
  }
};

App *makeMonitor() { return new Monitor(); }
