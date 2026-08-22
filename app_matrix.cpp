// Matrix rain - screensaver and standalone app.
// Columns of glyphs fall at independent speeds with a bright leading head and
// a fading tail, drawn straight into the canvas.
#include "apps.h"
#include "ui.h"

static const int kColW = 6;                      // size-1 glyph width
static const int kCols = PANEL_W / kColW;        // 28 columns
static const int kRowH = 10;
static const int kRows = PANEL_H / kRowH + 1;

static const char kGlyphs[] =
    "0123456789ABCDEFXYZ<>[]{}/\\|=+*#$%&@!?";
static const int kGlyphCount = sizeof(kGlyphs) - 1;

class MatrixRain : public App {
 public:
  const char *name() const override { return "MATRIX"; }

  void onEnter() override {
    last_ = 0;
    for (int c = 0; c < kCols; c++) {
      head_[c] = -(float)(esp_random() % (kRows * 2));
      speed_[c] = 6.0f + (esp_random() % 22);      // rows/sec
      tail_[c] = 6 + (esp_random() % 12);
    }
  }

  bool render() override {
    uint32_t now = millis();
    if (last_ == 0) last_ = now;
    float dt = (now - last_) / 1000.0f;
    if (dt < 0.04f) return false;                  // 25fps
    if (dt > 0.15f) dt = 0.15f;
    last_ = now;

    gfx->fillScreen(C_BLACK);
    gfx->setTextSize(1);

    for (int c = 0; c < kCols; c++) {
      head_[c] += speed_[c] * dt;
      if (head_[c] - tail_[c] > kRows) {           // fully off the bottom
        head_[c] = -(float)(esp_random() % 12);
        speed_[c] = 6.0f + (esp_random() % 22);
        tail_[c] = 6 + (esp_random() % 12);
      }

      int headRow = (int)head_[c];
      for (int t = 0; t < tail_[c]; t++) {
        int row = headRow - t;
        if (row < 0 || row >= kRows) continue;

        // Head is white-hot, the tail fades through green to black.
        uint16_t col;
        if (t == 0)          col = C_WHITE;
        else if (t < 3)      col = C_PHOS;
        else if (t < tail_[c] / 2) col = C_PHOS_MID;
        else                 col = C_PHOS_DARK;

        // Glyph is a function of position so a column looks stable while it
        // falls, instead of reshuffling every frame.
        char g = kGlyphs[(c * 31 + row * 17 + (int)(now / 220)) % kGlyphCount];
        gfx->setTextColor(col);
        gfx->setCursor(c * kColW, row * kRowH);
        gfx->write(g);
      }
    }

    tScanlines();
    return true;
  }

 private:
  uint32_t last_ = 0;
  float head_[kCols];
  float speed_[kCols];
  int tail_[kCols];
};

App *makeMatrix() { return new MatrixRain(); }
