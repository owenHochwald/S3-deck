// Data logger - appends telemetry to a CSV on the microSD card.
#include "apps.h"
#include "ui.h"
#include "imu.h"

#include <WiFi.h>
#include <SD_MMC.h>
#include <time.h>

static const char *kLogPath = "/telemetry.csv";
static const uint32_t kIntervalMs = 5000;

// Shared with the app below. Sampling is driven from loop() rather than from
// render(): a logger that only records while you happen to be looking at its
// screen is not a logger.
static uint32_t s_lastSample = 0;
static uint32_t s_rows = 0;
static uint32_t s_fileSize = 0;
static bool s_headerChecked = false;
static char s_lastRow[40] = "";

static void ensureHeader() {
  if (s_headerChecked || !sdAvailable()) return;
  s_headerChecked = true;
  if (!SD_MMC.exists(kLogPath)) {
    File f = SD_MMC.open(kLogPath, FILE_WRITE);
    if (f) {
      f.println("iso_time,uptime_s,heap_free,load_pct,rssi,ax,ay,az,temp_c");
      f.close();
      Serial.printf("[log] created %s\n", kLogPath);
    }
  } else {
    File f = SD_MMC.open(kLogPath, FILE_READ);
    if (f) { s_fileSize = f.size(); f.close(); }
    Serial.printf("[log] appending to existing %s (%u bytes)\n",
                  kLogPath, (unsigned)s_fileSize);
  }
}

void loggerTick() {
  if (!sdAvailable()) return;
  ensureHeader();

  uint32_t now = millis();
  if (s_lastSample != 0 && (now - s_lastSample) < kIntervalMs) return;
  s_lastSample = now;

  char stamp[24] = "unsynced";
  time_t nowSec = time(nullptr);
  if (nowSec > 1577836800) {
    struct tm t;
    localtime_r(&nowSec, &t);
    strftime(stamp, sizeof(stamp), "%Y-%m-%dT%H:%M:%S", &t);
  }

  ImuSample s{};
  bool haveImu = imuRead(s);

  File f = SD_MMC.open(kLogPath, FILE_APPEND);
  if (!f) {
    Serial.println("[log] append failed");
    return;
  }
  f.printf("%s,%lu,%u,%u,%d,%.3f,%.3f,%.3f,%.1f\n",
           stamp, (unsigned long)(millis() / 1000),
           (unsigned)ESP.getFreeHeap(), (unsigned)cpuLoadPct(),
           (int)WiFi.RSSI(),
           haveImu ? s.ax : 0.0f, haveImu ? s.ay : 0.0f,
           haveImu ? s.az : 0.0f, haveImu ? s.tempC : 0.0f);
  s_fileSize = f.size();
  f.close();

  s_rows++;
  snprintf(s_lastRow, sizeof(s_lastRow), "%s", stamp);
}

uint32_t loggerRows() { return s_rows; }

class DataLogger : public App {
 public:
  const char *name() const override { return "LOG"; }

  void onEnter() override { lastDraw_ = 0; }

  bool render() override {
    uint32_t now = millis();
    if (lastDraw_ != 0 && (now - lastDraw_) < 500) return false;
    lastDraw_ = now;

    gfx->fillScreen(C_BLACK);
    tPrint(8, 6, 1, C_PHOS_MID, "root@esp32-s3");
    tPrint(8 + 13 * 6, 6, 1, C_PHOS_DARK, ":~$ logger");
    tRule(20, C_PHOS_DARK);

    if (!sdAvailable()) {
      tFieldFit(8, 34, 2, "SD", "NO CARD", C_ALERT);
      tPrint(8, 70, 2, C_PHOS_MID, "INSERT A");
      tPrint(8, 92, 2, C_PHOS_MID, "MICROSD");
      tPrint(8, 114, 2, C_PHOS_MID, "CARD");
      tPrint(8, 144, 2, C_PHOS, "FAT32");
      tPrint(8, 168, 2, C_PHOS_MID, "THEN RESET");
      tCorners(C_PHOS_DARK);
      tScanlines();
      return true;
    }

    char v[24];
    tFieldFit(8, 34, 2, "SD", "LOGGING", C_PHOS);
    snprintf(v, sizeof(v), "%lu", (unsigned long)s_rows);
    tFieldFit(8, 56, 2, "ROWS", v, C_PHOS_MID);
    snprintf(v, sizeof(v), "%.1fKB", s_fileSize / 1024.0f);
    tFieldFit(8, 78, 2, "SIZE", v, C_PHOS_MID);

    uint32_t since = millis() - s_lastSample;
    tPrint(8, 106, 2, C_AMBER, "NEXT WRITE");
    tBar(8, 130, gfx->width() - 16, 7,
         (float)since / (float)kIntervalMs, C_PHOS, C_PHOS_DARK);

    tRule(150, C_PHOS_DARK);
    tPrint(8, 160, 2, C_AMBER, "FILE");
    tPrintFit(8, 184, 2, C_PHOS_MID, "%s", kLogPath);

    tRule(202, C_PHOS_DARK);
    tPrint(8, 212, 2, C_AMBER, "LAST ROW");
    tPrintFit(8, 238, 2, C_PHOS_MID, "%s", s_lastRow[0] ? s_lastRow : "(none yet)");

    tHexStream(8, 274, 26, s_rows, C_PHOS_DARK);
    tPrint(8, 300, 1, C_PHOS_MID, ">");
    tCursor(20, 300, 1, C_PHOS);

    tCorners(C_PHOS_DARK);
    tScanlines();
    return true;
  }

 private:
  uint32_t lastDraw_ = 0;
};

App *makeDataLogger() { return new DataLogger(); }
