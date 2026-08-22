#include "ota.h"
#include "board.h"
#include "ui.h"
#include "config.h"

#include <WiFi.h>
#include <ArduinoOTA.h>

static bool s_active = false;
static uint8_t s_pct = 0;
static uint8_t s_lastDrawn = 255;

bool otaActive() { return s_active; }
uint8_t otaProgress() { return s_pct; }
void otaSetActive(bool on) { s_active = on; s_lastDrawn = 255; }
void otaSetProgress(uint8_t pct) { s_pct = pct; }

void otaDrawProgress(const char *phase, uint8_t pct, bool error) {
  // Throttle: redrawing on every packet would throttle the transfer itself.
  if (!error && pct == s_lastDrawn) return;
  s_lastDrawn = pct;

  gfx->fillScreen(C_BLACK);
  tPrint(8, 6, 1, C_PHOS_MID, "root@esp32-s3");
  tPrint(8 + 13 * 6, 6, 1, C_PHOS_DARK, ":~$ ota");
  tRule(20, C_PHOS_DARK);

  tPrint(8, 60, 3, error ? C_ALERT : C_AMBER, error ? "FAILED" : "UPDATE");
  tPrintFit(8, 100, 2, C_PHOS_MID, "%s", phase);

  char v[8];
  snprintf(v, sizeof(v), "%u%%", pct);
  tPrint(8, 140, 5, error ? C_ALERT : C_PHOS, "%s", v);

  tBar(8, 200, gfx->width() - 16, 10, pct / 100.0f,
       error ? C_ALERT : C_PHOS, C_PHOS_DARK);

  if (!error) {
    tPrint(8, 232, 2, C_PHOS_DARK, "DO NOT");
    tPrint(8, 254, 2, C_PHOS_DARK, "UNPLUG");
  } else {
    tPrint(8, 232, 2, C_PHOS_MID, "REBOOTING");
  }

  tCorners(C_PHOS_DARK);
  tScanlines();
  gfxFlush();
}

void otaBegin() {
  if (WiFi.status() != WL_CONNECTED) return;

  ArduinoOTA.setHostname("s3deck");
#ifdef OTA_PASSWORD
  if (strlen(OTA_PASSWORD) > 0) ArduinoOTA.setPassword(OTA_PASSWORD);
#endif

  ArduinoOTA.onStart([]() {
    s_active = true;
    s_pct = 0;
    setLed(0xFF8000);  // amber: do not unplug
    Serial.println("[ota] update starting");
    otaDrawProgress(ArduinoOTA.getCommand() == U_FLASH ? "firmware" : "filesystem",
                    0, false);
  });

  ArduinoOTA.onProgress([](unsigned int done, unsigned int total) {
    s_pct = total ? (uint8_t)((done * 100ULL) / total) : 0;
    otaDrawProgress("receiving", s_pct, false);
  });

  ArduinoOTA.onEnd([]() {
    s_pct = 100;
    otaDrawProgress("rebooting", 100, false);
    setLed(0x00FF00);
    Serial.println("[ota] complete, rebooting");
  });

  ArduinoOTA.onError([](ota_error_t e) {
    const char *why = "unknown";
    switch (e) {
      case OTA_AUTH_ERROR:    why = "auth failed"; break;
      case OTA_BEGIN_ERROR:   why = "begin failed"; break;
      case OTA_CONNECT_ERROR: why = "connect failed"; break;
      case OTA_RECEIVE_ERROR: why = "receive failed"; break;
      case OTA_END_ERROR:     why = "end failed"; break;
    }
    Serial.printf("[ota] error: %s\n", why);
    otaDrawProgress(why, s_pct, true);
    setLed(0xFF0000);
    s_active = false;
  });

  ArduinoOTA.begin();
  Serial.printf("[ota] network port ready at %s:3232 (s3deck.local)\n",
                WiFi.localIP().toString().c_str());
}

void otaTick() { ArduinoOTA.handle(); }
