#include "nowplaying.h"
#include "board.h"
#include <PNGdec.h>

static NowPlaying s_np = {};
static uint8_t *s_png = nullptr;
static size_t s_pngLen = 0;
static bool s_pngOverflow = false;

static uint16_t *s_art = nullptr;   // decoded RGB565
static int s_artW = 0, s_artH = 0;

static PNG s_dec;

const NowPlaying &npState() { return s_np; }

bool npSetMeta(const char *title, const char *artist, const char *album,
               bool playing, float position, float duration) {
  if (!title) return false;
  snprintf(s_np.title, sizeof(s_np.title), "%s", title);
  snprintf(s_np.artist, sizeof(s_np.artist), "%s", artist ? artist : "");
  snprintf(s_np.album, sizeof(s_np.album), "%s", album ? album : "");
  s_np.playing = playing;
  s_np.position = position;
  s_np.duration = duration;
  s_np.updated = millis();
  return true;
}

uint8_t *npArtPngBuffer() {
  if (!s_png) {
    s_png = (uint8_t *)ps_malloc(NP_ART_PNG_MAX);
    if (!s_png) Serial.println("[np] PSRAM alloc for PNG staging failed");
  }
  return s_png;
}

void npArtBeginUpload() {
  npArtPngBuffer();
  s_pngLen = 0;
  s_pngOverflow = false;
}

bool npArtAppend(const uint8_t *data, size_t len) {
  if (!s_png) return false;
  if (s_pngLen + len > NP_ART_PNG_MAX) {
    s_pngOverflow = true;  // keep draining the upload, just stop storing
    return false;
  }
  memcpy(s_png + s_pngLen, data, len);
  s_pngLen += len;
  return true;
}

// PNGdec writes each decoded line straight into our RGB565 buffer.
static int artDraw(PNGDRAW *draw) {
  if (!s_art || draw->y >= s_artH) return 1;
  int w = draw->iWidth > s_artW ? s_artW : draw->iWidth;
  s_dec.getLineAsRGB565(draw, s_art + (size_t)draw->y * s_artW,
                        PNG_RGB565_LITTLE_ENDIAN, 0xFFFFFFFF);
  (void)w;
  return 1;
}

bool npArtCommit() {
  if (!s_png || s_pngLen == 0 || s_pngOverflow) {
    Serial.printf("[np] art rejected (len=%u overflow=%d)\n",
                  (unsigned)s_pngLen, (int)s_pngOverflow);
    return false;
  }

  int rc = s_dec.openRAM(s_png, s_pngLen, artDraw);
  if (rc != PNG_SUCCESS) {
    Serial.printf("[np] PNG open failed rc=%d\n", rc);
    return false;
  }

  int w = s_dec.getWidth(), h = s_dec.getHeight();
  if (w > NP_ART_DIM) w = NP_ART_DIM;
  if (h > NP_ART_DIM) h = NP_ART_DIM;

  if (!s_art) {
    s_art = (uint16_t *)ps_malloc((size_t)NP_ART_DIM * NP_ART_DIM * 2);
    if (!s_art) {
      Serial.println("[np] PSRAM alloc for art failed");
      s_dec.close();
      return false;
    }
  }
  s_artW = w;
  s_artH = h;

  rc = s_dec.decode(nullptr, 0);
  s_dec.close();
  if (rc != PNG_SUCCESS) {
    Serial.printf("[np] PNG decode failed rc=%d\n", rc);
    return false;
  }

  s_np.haveArt = true;
  Serial.printf("[np] art decoded %dx%d from %u bytes\n", w, h, (unsigned)s_pngLen);
  return true;
}

const uint16_t *npArtPixels(int &w, int &h) {
  w = s_artW;
  h = s_artH;
  return s_np.haveArt ? s_art : nullptr;
}

float npPosition() {
  if (!s_np.playing) return s_np.position;
  float drift = (millis() - s_np.updated) / 1000.0f;
  float pos = s_np.position + drift;
  if (s_np.duration > 0.5f && pos > s_np.duration) pos = s_np.duration;
  return pos;
}

bool npFresh() {
  // The bridge pushes every couple of seconds; treat silence as "gone".
  return s_np.updated != 0 && (millis() - s_np.updated) < 15000;
}
