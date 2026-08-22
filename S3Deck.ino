// Waveshare ESP32-S3-LCD-1.47B - multi-app firmware.
//
// One firmware, several screens. The BOOT button (GPIO 0) cycles between them,
// so switching modes never requires a reflash.
//
// Hardware notes and debugging gotchas live in CLAUDE.md. WiFi credentials and
// timezone live in config.h.

#include "board.h"
#include "apps.h"
#include "config.h"
#include "ui.h"
#include "imu.h"
#include "ota.h"

#include <WiFi.h>
#include <time.h>
#include <sys/time.h>

// --- App registry -----------------------------------------------------------
// More apps get appended here as they're built.
App *gApps[10] = {nullptr};  // filled in setup(); static init order isn't guaranteed
const int gAppCount = 10;

static int gCurrent = 0;

// Screensaver is a separate instance so entering it never disturbs the app
// underneath - coming back resumes exactly where you were.
static App *gScreensaver = nullptr;
static bool screensaver_ = false;
static uint32_t lastInput_ = 0;
static const uint32_t kIdleMs = 90000;

// --- Boot progress ----------------------------------------------------------
// Scrolling terminal boot log. Lines accumulate so it reads like a real console
// coming up rather than a series of unrelated splash screens.
#define BOOT_LOG_MAX 14
static char sBootLog[BOOT_LOG_MAX][30];
static uint16_t sBootColor[BOOT_LOG_MAX];
static int sBootCount = 0;

static void splash(const char *line, uint16_t color) {
  if (sBootCount == BOOT_LOG_MAX) {  // scroll up
    for (int i = 1; i < BOOT_LOG_MAX; i++) {
      memcpy(sBootLog[i - 1], sBootLog[i], sizeof(sBootLog[0]));
      sBootColor[i - 1] = sBootColor[i];
    }
    sBootCount--;
  }
  snprintf(sBootLog[sBootCount], sizeof(sBootLog[0]), "%s", line);
  sBootColor[sBootCount] = color;
  sBootCount++;

  gfx->fillScreen(C_BLACK);
  tPrint(6, 6, 1, C_PHOS_MID, "ESP32-S3-LCD-1.47B");
  tPrint(6, 16, 1, C_PHOS_DARK, "bootloader v1.0");
  tRule(28, C_PHOS_DARK);

  for (int i = 0; i < sBootCount; i++) {
    tPrint(6, 38 + i * 12, 1, C_PHOS_DARK, ">");
    tPrint(18, 38 + i * 12, 1, sBootColor[i], "%s", sBootLog[i]);
  }
  tCursor(18, 38 + sBootCount * 12, 1, C_PHOS);

  tCorners(C_PHOS_DARK);
  tScanlines();
  gfxFlush();
  Serial.printf("[boot] %s\n", line);
}

static bool connectWiFi(uint32_t timeoutMs) {
  if (strcmp(WIFI_SSID, "YOUR_WIFI_NAME") == 0) {
    splash("wifi: no credentials", C_ALERT);
    splash("edit config.h", C_AMBER);
    Serial.println("[wifi] config.h still has placeholder credentials.");
    delay(2500);
    return false;
  }

  splash("wifi: associating...", C_PHOS_MID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  uint32_t start = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - start) < timeoutMs) {
    delay(250);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() != WL_CONNECTED) {
    // Nearly always a 5GHz SSID or a typo'd password.
    splash("wifi: FAILED (2.4GHz?)", C_ALERT);
    Serial.println("[wifi] failed - is the SSID 2.4GHz?");
    delay(2000);
    return false;
  }

  Serial.printf("[wifi] connected, IP %s, RSSI %d dBm\n",
                WiFi.localIP().toString().c_str(), WiFi.RSSI());
  return true;
}

static void syncTime() {
  splash("ntp: syncing clock...", C_PHOS_MID);
  configTzTime(TIME_ZONE, NTP_SERVER_1, NTP_SERVER_2);

  struct tm t;
  if (getLocalTime(&t, 10000)) {
    Serial.printf("[time] synced: %04d-%02d-%02d %02d:%02d:%02d\n",
                  t.tm_year + 1900, t.tm_mon + 1, t.tm_mday,
                  t.tm_hour, t.tm_min, t.tm_sec);
  } else {
    Serial.println("[time] NTP sync failed");
  }
}

void setup() {
  Serial.begin(115200);
  // Without this, Serial writes BLOCK whenever no host is draining the USB CDC
  // port, which stalls the render loop every heartbeat. 0 = drop instead.
  Serial.setTxTimeoutMs(0);
  delay(3000);  // native USB CDC needs this before the host attaches

  Serial.println("\n=== ESP32-S3-LCD-1.47B multi-app firmware ===");

  if (!boardInit()) {
    // Display is dead; blink red forever so there's still a signal.
    while (true) {
      setLed(0xFF0000);
      delay(300);
      setLed(0);
      delay(300);
    }
  }

  gApps[0] = makeWatchFace();
  gApps[1] = makeSysInfo();
  gApps[2] = makeMotion();
  gApps[3] = makeWebServer();
  gApps[4] = makeImageViewer();
  gApps[5] = makeDataLogger();
  gApps[6] = makeMonitor();
  gApps[7] = makeNowPlaying();
  gApps[8] = makeGame();
  gApps[9] = makeMatrix();
  gScreensaver = makeMatrix();

  splash("sd: probing slot...", C_PHOS_MID);
  bool sdOk = sdInit();  // optional; apps degrade if absent
  splash(sdOk ? "sd: mounted" : "sd: no card", sdOk ? C_PHOS : C_PHOS_DARK);

  bool imuOk = imuPresent() && imuBegin();
  splash(imuOk ? "imu: QMI8658 online" : "imu: absent",
         imuOk ? C_PHOS : C_PHOS_DARK);

  bool online = connectWiFi(20000);
  if (online) {
    char ipline[30];
    snprintf(ipline, sizeof(ipline), "wifi: %s", WiFi.localIP().toString().c_str());
    splash(ipline, C_PHOS);
    syncTime();
    webServerBegin();
    splash("httpd: port 80", C_PHOS);
    otaBegin();
    splash("ota: s3deck.local", C_PHOS);
    splash("system ready", C_PHOS);
    delay(600);
  }
  setLed(0x00FF00);  // phosphor green to match the terminal theme

  gApps[gCurrent]->onEnter();
}

void loop() {
  if (buttonPressed() && gAppCount > 1) {
    lastInput_ = millis();
    if (screensaver_) {
      // First press just dismisses the screensaver.
      screensaver_ = false;
      gApps[gCurrent]->onEnter();
      Serial.println("[app] screensaver dismissed");
    } else {
      gApps[gCurrent]->onExit();
      gCurrent = (gCurrent + 1) % gAppCount;
      gApps[gCurrent]->onEnter();
      Serial.printf("[app] -> %s\n", gApps[gCurrent]->name());
    }
  }

  // Idle out into matrix rain, but never over an app you're watching on
  // purpose: the clock, music, game and matrix screens all stay put.
  bool screensaverEligible =
      (gCurrent != 0 && gCurrent != 7 && gCurrent != 8 && gCurrent != 9);
  if (!screensaver_ && screensaverEligible &&
      (millis() - lastInput_) > kIdleMs) {
    screensaver_ = true;
    gScreensaver->onEnter();
    Serial.println("[app] idle -> matrix rain");
  }

  App *visible = screensaver_ ? gScreensaver : gApps[gCurrent];

  otaTick();
  // While an update is streaming, the OTA handler owns the screen entirely.
  if (otaActive()) {
    delay(1);
    return;
  }

  loadBusyBegin();
  webServerTick();  // keep HTTP responsive regardless of the visible app
  loggerTick();     // and keep logging regardless of it too

  if (visible->render()) {
    gfxFlush();
  }
  loadBusyEnd();

  // Repeating heartbeat: without this, a serial listener that attaches after
  // boot sees total silence and looks like a dead board (CLAUDE.md gotcha #4).
  static uint32_t lastBeat = 0;
  if (millis() - lastBeat > 10000) {
    lastBeat = millis();
    struct timeval tv;
    gettimeofday(&tv, nullptr);
    struct tm t;
    char stamp[40] = "no-time";
    if (tv.tv_sec > 1577836800) {
      localtime_r(&tv.tv_sec, &t);
      char base[32];
      strftime(base, sizeof(base), "%Y-%m-%d %H:%M:%S", &t);
      snprintf(stamp, sizeof(stamp), "%s.%03d", base, (int)(tv.tv_usec / 1000));
    }
    Serial.printf("[%6lus] app=%s wifi=%s ip=%s time=%s heap=%u\n",
                  (unsigned long)(millis() / 1000),
                  visible->name(),
                  WiFi.status() == WL_CONNECTED ? "up" : "down",
                  WiFi.localIP().toString().c_str(),
                  stamp, (unsigned)ESP.getFreeHeap());
  }

  delay(20);
}
