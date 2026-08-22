#include "ui.h"
#include <stdarg.h>

void tPrint(int16_t x, int16_t y, uint8_t size, uint16_t color, const char *fmt, ...) {
  char buf[64];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);

  gfx->setTextSize(size);
  gfx->setTextColor(color);
  gfx->setCursor(x, y);
  gfx->print(buf);
}

void tRule(int16_t y, uint16_t color) {
  // Dashed rather than solid - reads as a terminal separator.
  for (int16_t x = 6; x < gfx->width() - 6; x += 4) {
    gfx->drawFastHLine(x, y, 2, color);
  }
}

void tField(int16_t x, int16_t y, uint8_t size, const char *tag, const char *value, uint16_t valueColor) {
  gfx->setTextSize(size);
  gfx->setTextColor(C_PHOS_DARK);
  gfx->setCursor(x, y);
  gfx->print("[");
  gfx->setTextColor(C_PHOS_MID);
  gfx->print(tag);
  gfx->setTextColor(C_PHOS_DARK);
  gfx->print("] ");
  gfx->setTextColor(valueColor);
  gfx->print(value);
}

void tBar(int16_t x, int16_t y, int16_t w, int16_t h, float frac, uint16_t on, uint16_t off) {
  const int16_t seg = 5;      // segment width
  const int16_t gap = 2;
  int total = (w + gap) / (seg + gap);
  int lit = (int)(total * frac + 0.5f);
  for (int i = 0; i < total; i++) {
    gfx->fillRect(x + i * (seg + gap), y, seg, h, i < lit ? on : off);
  }
}

void tCorners(uint16_t color) {
  const int16_t L = 10;
  int16_t w = gfx->width(), h = gfx->height();
  gfx->drawFastHLine(0, 0, L, color);       gfx->drawFastVLine(0, 0, L, color);
  gfx->drawFastHLine(w - L, 0, L, color);   gfx->drawFastVLine(w - 1, 0, L, color);
  gfx->drawFastHLine(0, h - 1, L, color);   gfx->drawFastVLine(0, h - L, L, color);
  gfx->drawFastHLine(w - L, h - 1, L, color); gfx->drawFastVLine(w - 1, h - L, L, color);
}

void tScanlines() {
  // No alpha blending available, so every third row goes black. On a real
  // panel this reads as CRT scanlines rather than as missing pixels.
  for (int16_t y = 0; y < gfx->height(); y += 3) {
    gfx->drawFastHLine(0, y, gfx->width(), C_BLACK);
  }
}

void tCursor(int16_t x, int16_t y, uint8_t size, uint16_t color) {
  if ((millis() / 500) % 2 == 0) {
    gfx->fillRect(x, y, 6 * size, 8 * size, color);
  }
}

void tHexStream(int16_t x, int16_t y, int chars, uint32_t seed, uint16_t color) {
  static const char *hex = "0123456789ABCDEF";
  uint32_t s = seed * 1664525u + 1013904223u;  // cheap LCG, deterministic per seed
  gfx->setTextSize(1);
  gfx->setTextColor(color);
  gfx->setCursor(x, y);
  for (int i = 0; i < chars; i++) {
    s = s * 1664525u + 1013904223u;
    gfx->print(hex[(s >> 16) & 0x0F]);
  }
}

uint8_t tFitSize(const char *s, int16_t x, uint8_t maxSize) {
  int16_t avail = gfx->width() - x - 4;
  int16_t len = (int16_t)strlen(s);
  for (uint8_t sz = maxSize; sz > 1; sz--) {
    if (len * 6 * sz <= avail) return sz;
  }
  return 1;
}

void tPrintFit(int16_t x, int16_t y, uint8_t maxSize, uint16_t color, const char *fmt, ...) {
  char buf[64];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  tPrint(x, y, tFitSize(buf, x, maxSize), color, "%s", buf);
}

void tFieldFit(int16_t x, int16_t y, uint8_t maxSize, const char *tag,
               const char *value, uint16_t valueColor) {
  char whole[64];
  snprintf(whole, sizeof(whole), "[%s] %s", tag, value);
  uint8_t sz = tFitSize(whole, x, maxSize);

  gfx->setTextSize(sz);
  gfx->setTextColor(C_PHOS_DARK);
  gfx->setCursor(x, y);
  gfx->print("[");
  gfx->setTextColor(C_PHOS_MID);
  gfx->print(tag);
  gfx->setTextColor(C_PHOS_DARK);
  gfx->print("] ");
  gfx->setTextColor(valueColor);
  gfx->print(value);
}

int16_t tStat(int16_t x, int16_t y, const char *label, const char *value,
              uint8_t valueSize, uint16_t valueColor) {
  tPrint(x, y, 1, C_PHOS_DARK, "%s", label);
  y += 12;
  tPrintFit(x, y, valueSize, valueColor, "%s", value);
  return y + 8 * tFitSize(value, x, valueSize) + 6;
}
