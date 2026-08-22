// NOW PLAYING - album art and track metadata pushed over WiFi from the Mac.
// Nothing here touches the SD card; art is streamed straight into PSRAM.
#include "apps.h"
#include "ui.h"
#include "nowplaying.h"

class NowPlayingApp : public App {
 public:
  const char *name() const override { return "MUSIC"; }

  void onEnter() override { last_ = 0; }

  bool render() override {
    uint32_t now = millis();
    if (last_ != 0 && (now - last_) < 200) return false;  // 5fps
    last_ = now;

    gfx->fillScreen(C_BLACK);
    tPrint(8, 6, 1, C_PHOS_MID, "root@esp32-s3");
    tPrint(8 + 13 * 6, 6, 1, C_PHOS_DARK, ":~$ nowplaying");
    tRule(20, C_PHOS_DARK);

    if (!npFresh()) {
      drawWaiting();
      tCorners(C_PHOS_DARK);
      tScanlines();
      return true;
    }

    const NowPlaying &np = npState();

    // --- album art ---
    int aw = 0, ah = 0;
    const uint16_t *px = npArtPixels(aw, ah);
    if (px && aw > 0 && ah > 0) {
      int16_t ax = (gfx->width() - aw) / 2;
      gfx->draw16bitRGBBitmap(ax, 30, (uint16_t *)px, aw, ah);
      gfx->drawRect(ax - 1, 29, aw + 2, ah + 2, C_PHOS_DARK);
    } else {
      // No art yet - a placeholder keeps the layout stable.
      int16_t d = NP_ART_DIM, ax = (gfx->width() - d) / 2;
      gfx->drawRect(ax, 30, d, d, C_PHOS_DARK);
      tPrint(ax + 22, 30 + d / 2 - 8, 2, C_PHOS_DARK, "NO ART");
    }

    int16_t y = 30 + (ah > 0 ? ah : NP_ART_DIM) + 8;

    // Title at size 2 => a 13-char window, matching the 10-15 chars that read
    // comfortably. Artist and album step down in brightness beneath it; the
    // font only comes in integer multiples, so hierarchy is carried by colour
    // rather than by a half-step in size.
    drawScrolled(np.title, y, 2, C_PHOS);              y += 20;
    drawScrolled(np.artist, y, 2, C_PHOS_MID, 700);    y += 18;
    drawScrolled(np.album, y, 1, C_PHOS_DARK, 1400);   y += 16;

    // --- transport ---
    const float pos = npPosition();
    float frac = (np.duration > 0.5f) ? (pos / np.duration) : 0.0f;
    if (frac < 0) frac = 0;
    if (frac > 1) frac = 1;
    tBar(8, y, gfx->width() - 16, 6, frac, C_PHOS, C_PHOS_DARK);
    y += 14;

    char l[16], r[16];
    fmtTime(pos, l, sizeof(l));
    fmtTime(np.duration, r, sizeof(r));
    tPrint(8, y, 2, C_PHOS_MID, "%s", l);
    tPrint(gfx->width() - 8 - (int16_t)strlen(r) * 12, y, 2, C_PHOS_MID, "%s", r);
    y += 22;
    tPrint(8, y, 2, np.playing ? C_PHOS : C_AMBER,
           np.playing ? "> PLAYING" : "|| PAUSED");

    tCorners(C_PHOS_DARK);
    tScanlines();
    return true;
  }

 private:
  uint32_t last_ = 0;

  void drawWaiting() {
    tPrint(8, 40, 3, C_AMBER, "NO SIGNAL");
    tPrint(8, 80, 2, C_PHOS_MID, "RUN THE MAC");
    tPrint(8, 102, 2, C_PHOS_MID, "BRIDGE:");
    tPrint(8, 132, 2, C_PHOS, "applemusic");
    tPrint(8, 154, 2, C_PHOS, "_bridge.py");
    tPrint(8, 190, 2, C_PHOS_MID, "PUSHES ART");
    tPrint(8, 212, 2, C_PHOS_MID, "OVER WIFI");
    tHexStream(8, 250, 26, millis() / 400, C_PHOS_DARK);
    tHexStream(8, 262, 26, millis() / 400 + 9, C_PHOS_DARK);
    tPrint(8, 290, 2, C_PHOS_MID, ">");
    tCursor(28, 290, 2, C_PHOS);
  }

  // Long text scrolls horizontally on ONE line. Critical detail: only the
  // window that fits is copied out - printing the whole remaining string is
  // what used to overflow the panel and wrap.
  void drawScrolled(const char *s, int16_t y, uint8_t size, uint16_t color,
                    uint32_t phase = 0) {
    const int16_t glyph = 6 * size;
    int fits = (gfx->width() - 16) / glyph;
    if (fits < 1) fits = 1;

    const int len = (int)strlen(s);
    char win[40];
    if (fits > (int)sizeof(win) - 1) fits = (int)sizeof(win) - 1;

    if (len <= fits) {
      tPrint(8, y, size, color, "%s", s);
      return;
    }

    // Dwell at each end so the text is actually readable, then slide.
    const uint32_t stepMs = 380;
    const int dwell = 5;
    int span = len - fits;
    uint32_t cycle = (uint32_t)(span + dwell * 2) * stepMs;
    uint32_t t = (millis() + phase) % cycle;
    int step = (int)(t / stepMs) - dwell;
    if (step < 0) step = 0;
    if (step > span) step = span;

    memcpy(win, s + step, fits);
    win[fits] = '\0';
    tPrint(8, y, size, color, "%s", win);
  }

  static void fmtTime(float sec, char *out, size_t n) {
    if (sec < 0) sec = 0;
    int s = (int)sec;
    snprintf(out, n, "%d:%02d", s / 60, s % 60);
  }
};

App *makeNowPlaying() { return new NowPlayingApp(); }
