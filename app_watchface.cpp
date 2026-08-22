// Watch face - phosphor terminal aesthetic.
// NTP-synced clock with millisecond readout, uptime/heap telemetry, scanlines.
#include "apps.h"
#include "ui.h"
#include "config.h"

#include <WiFi.h>
#include <time.h>
#include <sys/time.h>

static const char *kDays[] = {"SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT"};
static const char *kMonths[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN",
                                "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};

// Anything before 2020 means NTP hasn't landed yet.
static const time_t kSyncedEpoch = 1577836800;

// Whole canvas is pushed each frame (~11ms over SPI); 25fps leaves headroom.
static const int kFrameMs = 40;

class WatchFace : public App {
 public:
  const char *name() const override { return "CLOCK"; }

  void onEnter() override { lastKey_ = -1; netStamp_ = 0; }

  bool render() override {
    struct timeval tv;
    gettimeofday(&tv, nullptr);

    bool synced = (tv.tv_sec >= kSyncedEpoch);
    int ms = (int)(tv.tv_usec / 1000);

    int64_t key = (int64_t)tv.tv_sec * (1000 / kFrameMs) + (ms / kFrameMs);
    if (key == lastKey_) return false;
    lastKey_ = key;

    refreshNet();

    gfx->fillScreen(C_BLACK);
    drawHeader();

    if (synced) {
      struct tm t;
      localtime_r(&tv.tv_sec, &t);
      drawClock(t, ms);
      drawFooter(t);
    } else {
      tPrint(8, 150, 2, C_PHOS_MID, online_ ? "SYNCING" : "NO NET");
      tCursor(8 + 7 * 12, 150, 2, C_PHOS);
    }

    tCorners(C_PHOS_DARK);
    tScanlines();
    return true;
  }

 private:
  int64_t lastKey_ = -1;

  // WiFi state is cached: querying the stack every frame at 25fps caused
  // visible stalls, and toString() allocated a String each time.
  uint32_t netStamp_ = 0;
  bool online_ = false;
  char ip_[20] = "---.---.---.---";

  void refreshNet() {
    uint32_t now = millis();
    if (netStamp_ != 0 && (now - netStamp_) < 1000) return;
    netStamp_ = now;

    online_ = (WiFi.status() == WL_CONNECTED);
    if (online_) {
      IPAddress a = WiFi.localIP();
      snprintf(ip_, sizeof(ip_), "%u.%u.%u.%u", a[0], a[1], a[2], a[3]);
    } else {
      snprintf(ip_, sizeof(ip_), "---.---.---.---");
    }
  }

  void drawHeader() {
    tPrint(8, 6, 1, C_PHOS_MID, "root@esp32-s3");
    tPrint(8 + 13 * 6, 6, 1, C_PHOS_DARK, ":~$");
    tRule(20, C_PHOS_DARK);

    tField(8, 30, 2, "NET", online_ ? "ONLINE" : "OFFLINE",
           online_ ? C_PHOS : C_ALERT);
    tPrint(8, 52, 2, online_ ? C_PHOS_MID : C_PHOS_DARK, "%s", ip_);
    tRule(74, C_PHOS_DARK);
  }

  void drawClock(const struct tm &t, int ms) {
    int hour = t.tm_hour;
    const char *suffix = nullptr;
    if (!CLOCK_24_HOUR) {
      suffix = (hour < 12) ? "AM" : "PM";
      hour = hour % 12;
      if (hour == 0) hour = 12;
    }

    // Size 5 => 30px/glyph; "HH:MM" is 150px of the 172px width - the largest
    // the built-in font fits on this panel.
    char hhmm[8];
    snprintf(hhmm, sizeof(hhmm), "%02d:%02d", hour, t.tm_min);
    tPrint((gfx->width() - 5 * 30) / 2, 92, 5, C_PHOS, "%s", hhmm);

    // Seconds bright, milliseconds dimmed so the eye reads seconds first.
    char sec[8];
    snprintf(sec, sizeof(sec), ":%02d", t.tm_sec);
    tPrint(14, 142, 3, C_PHOS_MID, "%s", sec);
    tPrint(14 + 3 * 18, 142, 3, C_PHOS_DARK, ".%03d", ms);
    if (suffix) tPrint(gfx->width() - 2 * 18 - 10, 142, 3, C_AMBER, "%s", suffix);

    // Minute sweep, sub-second so it glides instead of stepping.
    tBar(8, 172, gfx->width() - 16, 7,
         (t.tm_sec + ms / 1000.0f) / 60.0f, C_PHOS, C_PHOS_DARK);
  }

  void drawFooter(const struct tm &t) {
    tRule(190, C_PHOS_DARK);

    // Size 2 (12px/glyph) so "SAT 22 AUG" fits one 172px line; size 3 wrapped.
    tPrint(8, 202, 2, C_PHOS, "%s", kDays[t.tm_wday]);
    tPrint(8 + 4 * 12, 202, 2, C_PHOS_MID, "%02d", t.tm_mday);
    tPrint(8 + 7 * 12, 202, 2, C_PHOS_MID, "%s", kMonths[t.tm_mon]);
    tPrint(8, 226, 2, C_PHOS_DARK, "%04d-%02d-%02d",
           t.tm_year + 1900, t.tm_mon + 1, t.tm_mday);

    tRule(252, C_PHOS_DARK);

    char buf[24];
    snprintf(buf, sizeof(buf), "%uKB", (unsigned)(ESP.getFreeHeap() / 1024));
    tField(8, 264, 2, "HEAP", buf, C_PHOS_MID);

    tPrint(8, 306, 1, C_PHOS_MID, ">");
    tCursor(20, 306, 1, C_PHOS);
  }
};

App *makeWatchFace() { return new WatchFace(); }
