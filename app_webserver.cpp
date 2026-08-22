// On-device web server. Serves a terminal-styled dashboard plus a small JSON
// API. The server runs whenever WiFi is up, not only while this app is visible.
#include "apps.h"
#include "ui.h"
#include "imu.h"
#include "nowplaying.h"
#include "ota.h"
#include <Update.h>

#include <WiFi.h>
#include <WebServer.h>
#include <SD_MMC.h>
#include <esp_system.h>
#include <time.h>

static WebServer server(80);
static bool s_running = false;
static uint32_t s_hits = 0;

static const char *resetReasonStr() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:  return "poweron";
    case ESP_RST_SW:       return "software";
    case ESP_RST_PANIC:    return "panic";
    case ESP_RST_INT_WDT:  return "int_wdt";
    case ESP_RST_TASK_WDT: return "task_wdt";
    case ESP_RST_DEEPSLEEP:return "deepsleep";
    case ESP_RST_BROWNOUT: return "brownout";
    case ESP_RST_EXT:      return "external";
    default:               return "unknown";
  }
}

static String jsonEsc(const char *in) {
  String o;
  for (const char *p = in; *p; p++) {
    if (*p == '"' || *p == '\\') { o += '\\'; o += *p; }
    else if ((uint8_t)*p < 0x20)   { o += ' '; }
    else                            { o += *p; }
  }
  return o;
}

static String jsonStatus() {
  ImuSample s;
  bool haveImu = imuRead(s);
  bool online = (WiFi.status() == WL_CONNECTED);
  time_t nowSec = time(nullptr);
  bool timeOk = nowSec > 1577836800;

  String j = "{";

  // --- identity / chip ---
  j += "\"chip\":{";
  j += "\"model\":\"" + String(ESP.getChipModel()) + "\"";
  j += ",\"revision\":" + String(ESP.getChipRevision());
  j += ",\"cores\":" + String(ESP.getChipCores());
  j += ",\"cpu_mhz\":" + String(getCpuFrequencyMhz());
  j += ",\"sdk\":\"" + String(ESP.getSdkVersion()) + "\"";
  j += ",\"temp_c\":" + String(temperatureRead(), 1);
  j += ",\"reset_reason\":\"" + String(resetReasonStr()) + "\"";
  j += "}";

  // --- memory ---
  j += ",\"memory\":{";
  j += "\"heap_free\":" + String(ESP.getFreeHeap());
  j += ",\"heap_total\":" + String(ESP.getHeapSize());
  j += ",\"heap_min_free\":" + String(ESP.getMinFreeHeap());
  j += ",\"heap_max_alloc\":" + String(ESP.getMaxAllocHeap());
  j += ",\"psram_free\":" + String(ESP.getFreePsram());
  j += ",\"psram_total\":" + String(ESP.getPsramSize());
  j += ",\"flash_size\":" + String(ESP.getFlashChipSize());
  j += ",\"sketch_size\":" + String(ESP.getSketchSize());
  j += ",\"sketch_free\":" + String(ESP.getFreeSketchSpace());
  j += "}";

  // --- network ---
  j += ",\"net\":{";
  j += "\"online\":" + String(online ? "true" : "false");
  if (online) {
    j += ",\"ssid\":\"" + jsonEsc(WiFi.SSID().c_str()) + "\"";
    j += ",\"ip\":\"" + WiFi.localIP().toString() + "\"";
    j += ",\"gateway\":\"" + WiFi.gatewayIP().toString() + "\"";
    j += ",\"subnet\":\"" + WiFi.subnetMask().toString() + "\"";
    j += ",\"dns\":\"" + WiFi.dnsIP().toString() + "\"";
    j += ",\"bssid\":\"" + String(WiFi.BSSIDstr()) + "\"";
    j += ",\"rssi\":" + String(WiFi.RSSI());
    j += ",\"channel\":" + String(WiFi.channel());
  }
  j += ",\"mac\":\"" + WiFi.macAddress() + "\"";
  j += "}";

  // --- storage ---
  j += ",\"storage\":{";
  j += "\"sd_mounted\":" + String(sdAvailable() ? "true" : "false");
  if (sdAvailable()) {
    j += ",\"sd_total\":" + String((unsigned long long)SD_MMC.totalBytes());
    j += ",\"sd_used\":" + String((unsigned long long)SD_MMC.usedBytes());
  }
  j += "}";

  // --- imu ---
  j += ",\"imu\":{";
  j += "\"present\":" + String(haveImu ? "true" : "false");
  if (haveImu) {
    float pitch, roll;
    imuTilt(s, pitch, roll);
    j += ",\"accel\":{\"x\":" + String(s.ax, 3) + ",\"y\":" + String(s.ay, 3) +
         ",\"z\":" + String(s.az, 3) + "}";
    j += ",\"gyro\":{\"x\":" + String(s.gx, 1) + ",\"y\":" + String(s.gy, 1) +
         ",\"z\":" + String(s.gz, 1) + "}";
    j += ",\"pitch\":" + String(pitch, 1);
    j += ",\"roll\":" + String(roll, 1);
    j += ",\"temp_c\":" + String(s.tempC, 1);
  }
  j += "}";

  // --- time ---
  j += ",\"time\":{";
  j += "\"synced\":" + String(timeOk ? "true" : "false");
  j += ",\"epoch\":" + String((long long)nowSec);
  if (timeOk) {
    struct tm t;
    localtime_r(&nowSec, &t);
    char iso[32];
    strftime(iso, sizeof(iso), "%Y-%m-%dT%H:%M:%S", &t);
    j += ",\"iso\":\"" + String(iso) + "\"";
  }
  j += "}";

  // --- now playing ---
  const NowPlaying &np = npState();
  j += ",\"nowplaying\":{";
  j += "\"fresh\":" + String(npFresh() ? "true" : "false");
  j += ",\"playing\":" + String(np.playing ? "true" : "false");
  j += ",\"title\":\"" + jsonEsc(np.title) + "\"";
  j += ",\"artist\":\"" + jsonEsc(np.artist) + "\"";
  j += ",\"album\":\"" + jsonEsc(np.album) + "\"";
  j += ",\"position\":" + String(np.position, 1);
  j += ",\"duration\":" + String(np.duration, 1);
  j += ",\"have_art\":" + String(np.haveArt ? "true" : "false");
  j += "}";

  j += ",\"uptime_s\":" + String(millis() / 1000);
  j += ",\"load_pct\":" + String(cpuLoadPct());
  j += ",\"ota\":{\"sketch_size\":" + String(ESP.getSketchSize()) +
       ",\"slot_free\":" + String(ESP.getFreeSketchSpace()) +
       ",\"active\":" + String(otaActive() ? "true" : "false") + "}";
  j += ",\"requests\":" + String(s_hits);
  j += "}";
  return j;
}

static void handleRoot() {
  s_hits++;
  // Styled to match the on-device UI: phosphor green terminal.
  String h = F(
      "<!doctype html><html><head><meta charset=utf-8>"
      "<meta name=viewport content='width=device-width,initial-scale=1'>"
      "<title>esp32-s3</title><style>"
      "body{background:#000;color:#0f0;font-family:ui-monospace,Menlo,monospace;"
      "margin:0;padding:24px;line-height:1.6}"
      ".w{max-width:640px;margin:0 auto}"
      "h1{font-size:16px;font-weight:400;color:#0a0;margin:0 0 4px}"
      "hr{border:0;border-top:1px dashed #060;margin:16px 0}"
      ".r{display:flex;justify-content:space-between;border-bottom:1px dotted #030;padding:4px 0}"
      ".k{color:#070}.v{color:#0f0}"
      "a{color:#fa0}"
      "</style></head><body><div class=w>"
      "<h1>root@esp32-s3:~$ status</h1><hr>"
      "<div id=o>loading...</div><hr>"
      "<div><a href='/api/status'>/api/status</a> &middot; "
      "<a href='/api/led?c=00FF00'>/api/led?c=RRGGBB</a> &middot; "
      "POST /api/nowplaying &middot; POST /api/art</div>"
      "<script>"
      "const F=(k,v)=>`<div class=r><span class=k>${k}</span><span class=v>${v}</span></div>`;"
      "async function t(){try{const r=await fetch('/api/status');const d=await r.json();"
      "let h='';h+=F('uptime',d.uptime_s+'s');h+=F('heap',(d.heap_free/1024|0)+' KB');"
      "h+=F('psram',(d.psram_free/1024|0)+' KB');h+=F('rssi',d.rssi+' dBm');"
      "h+=F('ip',d.ip);h+=F('sd',d.sd);h+=F('imu',d.imu);"
      "h+=F('chip',d.chip.model+' rev'+d.chip.revision+' @'+d.chip.cpu_mhz+'MHz');"
      "h+=F('chip temp',d.chip.temp_c+' C');"
      "h+=F('reset',d.chip.reset_reason);"
      "h+=F('psram',(d.memory.psram_free/1024|0)+' / '+(d.memory.psram_total/1024|0)+' KB');"
      "h+=F('ssid',d.net.ssid||'-');h+=F('mac',d.net.mac);"
      "h+=F('channel',d.net.channel||'-');"
      "h+=F('sd',d.storage.sd_mounted);"
      "if(d.imu.present){h+=F('accel',`${d.imu.accel.x} ${d.imu.accel.y} ${d.imu.accel.z}`);"
      "h+=F('gyro',`${d.imu.gyro.x} ${d.imu.gyro.y} ${d.imu.gyro.z}`);"
      "h+=F('tilt',`p${d.imu.pitch} r${d.imu.roll}`);h+=F('imu temp',d.imu.temp_c+' C');}"
      "h+=F('time',d.time.iso||'unsynced');"
      "if(d.nowplaying.fresh)h+=F('playing',d.nowplaying.title+' - '+d.nowplaying.artist);"
      "h+=F('requests',d.requests);"
      "document.getElementById('o').innerHTML=h;}catch(e){}}"
      "t();setInterval(t,1000);"
      "</script></div></body></html>");
  server.send(200, "text/html", h);
}

static void handleStatus() {
  s_hits++;
  server.send(200, "application/json", jsonStatus());
}

static void handleLed() {
  s_hits++;
  if (!server.hasArg("c")) {
    server.send(400, "application/json", "{\"error\":\"missing c=RRGGBB\"}");
    return;
  }
  uint32_t rgb = (uint32_t)strtoul(server.arg("c").c_str(), nullptr, 16);
  setLed(rgb);
  server.send(200, "application/json", "{\"ok\":true}");
}

// Metadata push from the Mac bridge: form-encoded so it stays tiny.
static void handleNowPlaying() {
  s_hits++;
  if (!server.hasArg("title")) {
    server.send(400, "application/json", "{\"error\":\"missing title\"}");
    return;
  }
  npSetMeta(server.arg("title").c_str(),
            server.arg("artist").c_str(),
            server.arg("album").c_str(),
            server.arg("playing") == "1",
            server.arg("position").toFloat(),
            server.arg("duration").toFloat());
  server.send(200, "application/json", "{\"ok\":true}");
}

// Album art arrives as a multipart upload and is streamed into PSRAM, so a
// 40KB PNG never has to exist as a String on the heap.
static void handleArtDone() {
  s_hits++;
  server.send(200, "application/json",
              npArtCommit() ? "{\"ok\":true}" : "{\"ok\":false}");
}

static void handleArtUpload() {
  HTTPUpload &up = server.upload();
  if (up.status == UPLOAD_FILE_START) {
    npArtBeginUpload();
  } else if (up.status == UPLOAD_FILE_WRITE) {
    npArtAppend(up.buf, up.currentSize);
  }
}

// The API console runs as a local file, so browsers need CORS to reach us.
static void sendCors() {
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.sendHeader("Access-Control-Allow-Methods", "GET, POST, OPTIONS");
  server.sendHeader("Access-Control-Allow-Headers", "Content-Type");
}

// Directory listing so the SD contents are visible without pulling the card.
static void handleSdList() {
  s_hits++;
  if (!sdAvailable()) {
    server.send(503, "application/json", "{\"error\":\"no card\"}");
    return;
  }
  String path = server.hasArg("path") ? server.arg("path") : "/";
  File dir = SD_MMC.open(path);
  if (!dir || !dir.isDirectory()) {
    server.send(404, "application/json", "{\"error\":\"not a directory\"}");
    return;
  }
  String j = "{\"path\":\"" + path + "\",\"entries\":[";
  bool first = true;
  for (File f = dir.openNextFile(); f; f = dir.openNextFile()) {
    if (!first) j += ",";
    first = false;
    j += "{\"name\":\"" + String(f.name()) + "\",\"dir\":" +
         String(f.isDirectory() ? "true" : "false") +
         ",\"size\":" + String((unsigned long)f.size()) + "}";
  }
  dir.close();
  j += "]}";
  server.send(200, "application/json", j);
}

// Tail of the telemetry CSV, streamed so a large file never hits the heap.
static void handleLogTail() {
  s_hits++;
  if (!sdAvailable()) {
    server.send(503, "text/plain", "no card");
    return;
  }
  File f = SD_MMC.open("/telemetry.csv", FILE_READ);
  if (!f) {
    server.send(404, "text/plain", "no telemetry.csv yet");
    return;
  }
  // Read at most the last 8KB rather than the whole log.
  const size_t kWindow = 8192;
  size_t size = f.size();
  if (size > kWindow) f.seek(size - kWindow);

  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/plain", "");
  uint8_t buf[512];
  while (f.available()) {
    size_t n = f.read(buf, sizeof(buf));
    if (n == 0) break;
    server.sendContent((const char *)buf, n);
  }
  f.close();
  server.sendContent("");
}

// --- Web OTA -----------------------------------------------------------------
// Streams a firmware image straight into the inactive OTA slot; the binary
// never has to fit in RAM.
static void handleOtaDone() {
  s_hits++;
  bool ok = !Update.hasError();
  server.sendHeader("Connection", "close");
  server.send(ok ? 200 : 500, "application/json",
              ok ? "{\"ok\":true,\"rebooting\":true}"
                 : "{\"ok\":false,\"error\":\"update failed\"}");
  if (ok) {
    otaDrawProgress("rebooting", 100, false);
    delay(400);
    ESP.restart();
  }
}

static void handleOtaUpload() {
  HTTPUpload &up = server.upload();

  if (up.status == UPLOAD_FILE_START) {
    Serial.printf("[ota] web upload: %s\n", up.filename.c_str());
    otaSetActive(true);
    setLed(0xFF8000);
    // UPDATE_SIZE_UNKNOWN: the size is checked against the partition as we go.
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
      Update.printError(Serial);
      otaDrawProgress("begin failed", 0, true);
      return;
    }
    otaDrawProgress("receiving", 0, false);

  } else if (up.status == UPLOAD_FILE_WRITE) {
    if (Update.write(up.buf, up.currentSize) != up.currentSize) {
      Update.printError(Serial);
      otaDrawProgress("write failed", otaProgress(), true);
      return;
    }
    // No Content-Length for the raw image, so progress is measured against
    // the partition size rather than the transfer.
    size_t written = Update.progress();
    size_t space = Update.size();
    uint8_t pct = space ? (uint8_t)((written * 100ULL) / space) : 0;
    if (pct > 100) pct = 100;
    otaSetProgress(pct);
    otaDrawProgress("receiving", pct, false);

  } else if (up.status == UPLOAD_FILE_END) {
    if (Update.end(true)) {
      Serial.printf("[ota] web upload complete: %u bytes\n", (unsigned)up.totalSize);
      otaSetProgress(100);
      setLed(0x00FF00);
    } else {
      Update.printError(Serial);
      otaDrawProgress("verify failed", otaProgress(), true);
      setLed(0xFF0000);
    }
    otaSetActive(false);
  }
}

void webServerBegin() {
  if (s_running || WiFi.status() != WL_CONNECTED) return;
  server.enableCORS(true);
  server.on("/api/ota", HTTP_POST, handleOtaDone, handleOtaUpload);
  server.on("/api/sd", handleSdList);
  server.on("/api/log", handleLogTail);
  server.on("/api/ping", []() { sendCors(); s_hits++;
            server.send(200, "application/json", "{\"pong\":true}"); });
  server.on("/", handleRoot);
  server.on("/api/status", handleStatus);
  server.on("/api/led", handleLed);
  server.on("/api/nowplaying", HTTP_POST, handleNowPlaying);
  server.on("/api/art", HTTP_POST, handleArtDone, handleArtUpload);
  server.onNotFound([]() { server.send(404, "text/plain", "not found"); });
  server.begin();
  s_running = true;
  Serial.printf("[web] listening on http://%s/\n", WiFi.localIP().toString().c_str());
}

// Must be pumped from loop() so the server stays responsive in every app.
void webServerTick() {
  if (s_running) server.handleClient();
}

class WebApp : public App {
 public:
  const char *name() const override { return "WEB"; }
  void onEnter() override { last_ = 0; }

  bool render() override {
    uint32_t now = millis();
    if (last_ != 0 && (now - last_) < 500) return false;
    last_ = now;

    gfx->fillScreen(C_BLACK);
    tPrint(8, 6, 1, C_PHOS_MID, "root@esp32-s3");
    tPrint(8 + 13 * 6, 6, 1, C_PHOS_DARK, ":~$ httpd");
    tRule(20, C_PHOS_DARK);

    bool up = (WiFi.status() == WL_CONNECTED) && s_running;
    // Short tag: "[HTTP] SERVING" is 14 chars and overflows 172px at size 2.
    tFieldFit(8, 34, 2, "WWW", up ? "SERVING" : "DOWN", up ? C_PHOS : C_ALERT);

    int16_t y = 60;
    if (up) {
      char url[32];
      IPAddress a = WiFi.localIP();
      snprintf(url, sizeof(url), "%u.%u.%u.%u", a[0], a[1], a[2], a[3]);
      y = tStat(8, y, "VISIT", url, 2, C_PHOS);
      tPrint(8, y, 1, C_PHOS_DARK, "port 80");
      y += 16;
    } else {
      y = tStat(8, y, "VISIT", "no network", 2, C_PHOS_DARK);
    }

    tRule(y, C_PHOS_DARK); y += 10;
    tPrint(8, y, 2, C_AMBER, "ROUTES"); y += 24;
    // Grouped under /api/ so each entry is short enough to read at size 2.
    tPrintFit(8, y, 2, C_PHOS_MID, "/"); y += 18;
    tPrint(8, y, 1, C_PHOS_DARK, "under /api/"); y += 14;
    tPrintFit(14, y, 2, C_PHOS_MID, "status"); y += 18;
    tPrintFit(14, y, 2, C_PHOS_MID, "led?c=hex"); y += 18;
    tPrintFit(14, y, 2, C_PHOS_MID, "nowplaying"); y += 18;
    tPrintFit(14, y, 2, C_PHOS_MID, "art"); y += 22;

    tRule(y, C_PHOS_DARK); y += 10;
    char v[16];
    snprintf(v, sizeof(v), "%lu", (unsigned long)s_hits);
    tFieldFit(8, y, 2, "REQS", v, C_PHOS_MID); y += 22;
    snprintf(v, sizeof(v), "%u%%", cpuLoadPct());
    tFieldFit(8, y, 2, "LOAD", v, C_PHOS_MID);

    tCorners(C_PHOS_DARK);
    tScanlines();
    return true;
  }

 private:
  uint32_t last_ = 0;
};

App *makeWebServer() { return new WebApp(); }
