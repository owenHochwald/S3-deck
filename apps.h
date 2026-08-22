// Minimal app framework. Each screen is an App; the BOOT button cycles them.
#pragma once

#include "board.h"

class App {
 public:
  virtual ~App() {}

  // Short name shown in the status bar.
  virtual const char *name() const = 0;

  // Called when the app becomes visible / is switched away from.
  virtual void onEnter() {}
  virtual void onExit() {}

  // Called continuously. Draw into `gfx`; the manager flushes for you.
  // Return true if anything was drawn (i.e. the frame needs pushing).
  virtual bool render() = 0;
};

// Registry, defined in the main sketch.
extern App *gApps[];
extern const int gAppCount;

App *makeWatchFace();
App *makeSysInfo();
App *makeMotion();
App *makeWebServer();
App *makeImageViewer();
App *makeDataLogger();
App *makeMonitor();
App *makeNowPlaying();
App *makeGame();
App *makeMatrix();

// Web server runs whenever WiFi is up, independent of which app is on screen.
void webServerBegin();
void webServerTick();

// Telemetry logging runs from loop() so it records regardless of the visible app.
void loggerTick();
uint32_t loggerRows();
