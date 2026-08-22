// Over-the-air firmware updates.
//
// Two paths, both landing in the inactive OTA slot:
//   1. Network port  - ArduinoOTA on :3232, driven by tools/build.sh --ota
//   2. Web upload    - POST a .bin to /api/ota from the console or curl
//
// The partition scheme (app3M_fat9M_16MB) already provides ota_0 and ota_1 at
// 3MB each, so no repartitioning is needed.
#pragma once

#include <Arduino.h>

void otaBegin();          // call once WiFi is up
void otaTick();           // pump from loop()

bool otaActive();         // true while an update is in flight
uint8_t otaProgress();    // 0-100

// Full-screen progress UI. Safe to call from inside an upload handler: it
// draws and flushes immediately rather than waiting for the render loop.
void otaDrawProgress(const char *phase, uint8_t pct, bool error);

// Shared by the web upload handler.
void otaSetActive(bool on);
void otaSetProgress(uint8_t pct);
