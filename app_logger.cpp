// Data logger - appends telemetry to a CSV on the microSD card.
#include "apps.h"
#include "ui.h"
#include "imu.h"

#include <WiFi.h>
#include <SD_MMC.h>
#include <time.h>

static const char *kLogPath = "/telemetry.csv";
static const uint32_t kIntervalMs = 5000;

class DataLogger : public App {
 public:
  const char *name() const override { return "LOG"; }

  void onEnter() override {
    lastDraw_ = 0;
    if (!headerChecked_ && sdAvailable()) {
      headerChecked_ = true;
      if (!SD_MMC.exists(kLogPath)) {
        File f = SD_MMC.open(kLogPath, FILE_WRITE);
        if (f) {
          f.println("iso_time,uptime_s,heap_free,rssi,ax,ay,az,temp_c");
          f.close();
          Serial.println("[log] created " + String(kLogPath));
        }
      }
    }
  }

  bool render() override {
    if (sdAvailable()) sample();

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
    tFieldFit(8, 34, 2, "SD", "MOUNTED", C_PHOS);
    snprintf(v, sizeof(v), "%lu", (unsigned long)rows_);
    tField(8, 56, 2, "ROWS", v, C_PHOS_MID);
    snprintf(v, sizeof(v), "%luB", (unsigned long)fileSize_);
    tField(8, 78, 2, "SIZE", v, C_PHOS_MID);

    uint32_t since = millis() - lastSample_;
    tPrint(8, 106, 2, C_AMBER, "NEXT WRITE");
    tBar(8, 130, gfx->width() - 16, 7,
         (float)since / (float)kIntervalMs, C_PHOS, C_PHOS_DARK);

    tRule(150, C_PHOS_DARK);
    tPrint(8, 160, 2, C_AMBER, "FILE");
    tPrint(8, 184, 1, C_PHOS_MID, "%s", kLogPath);

    tRule(202, C_PHOS_DARK);
    tPrint(8, 212, 2, C_AMBER, "LAST ROW");
    tPrint(8, 238, 1, C_PHOS_MID, "%s", lastRow_[0] ? lastRow_ : "(none yet)");

    tHexStream(8, 274, 26, rows_, C_PHOS_DARK);
    tPrint(8, 300, 1, C_PHOS_MID, ">");
    tCursor(20, 300, 1, C_PHOS);

    tCorners(C_PHOS_DARK);
    tScanlines();
    return true;
  }

 private:
  uint32_t lastDraw_ = 0;
  uint32_t lastSample_ = 0;
  uint32_t rows_ = 0;
  uint32_t fileSize_ = 0;
  bool headerChecked_ = false;
  char lastRow_[40] = "";

  void sample() {
    uint32_t now = millis();
    if (lastSample_ != 0 && (now - lastSample_) < kIntervalMs) return;
    lastSample_ = now;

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
    f.printf("%s,%lu,%u,%d,%.3f,%.3f,%.3f,%.1f\n",
             stamp, (unsigned long)(millis() / 1000),
             (unsigned)ESP.getFreeHeap(),
             (int)WiFi.RSSI(),
             haveImu ? s.ax : 0.0f, haveImu ? s.ay : 0.0f,
             haveImu ? s.az : 0.0f, haveImu ? s.tempC : 0.0f);
    fileSize_ = f.size();
    f.close();

    rows_++;
    snprintf(lastRow_, sizeof(lastRow_), "%s", stamp);
  }
};

App *makeDataLogger() { return new DataLogger(); }
