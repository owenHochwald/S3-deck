// Shared terminal-style UI primitives, so every app looks like one system.
#pragma once

#include "board.h"

// Text at an exact position (no centering), printf-style.
void tPrint(int16_t x, int16_t y, uint8_t size, uint16_t color, const char *fmt, ...);

// Horizontal rule made of dashes, terminal style.
void tRule(int16_t y, uint16_t color);

// "[TAG] value" readout line. Tag is bracketed and dim; value is bright.
void tField(int16_t x, int16_t y, uint8_t size, const char *tag, const char *value, uint16_t valueColor);

// Segmented progress bar: [####------]
void tBar(int16_t x, int16_t y, int16_t w, int16_t h, float frac, uint16_t on, uint16_t off);

// L-shaped registration marks in all four screen corners.
void tCorners(uint16_t color);

// CRT scanline overlay. Call LAST, after all content is drawn.
void tScanlines();

// Blinking block cursor (500ms period).
void tCursor(int16_t x, int16_t y, uint8_t size, uint16_t color);

// --- Width-aware text -------------------------------------------------------
// The panel is 172px and the built-in font is 6px/char, so at x=8 a line holds
// 27 chars at size 1, 13 at size 2, 9 at size 3. Rather than counting by hand
// (which is how every wrapped line so far got shipped), use these: they pick
// the largest size that actually fits and never wrap.

// Largest size <= maxSize at which `s` fits on one line starting at x.
uint8_t tFitSize(const char *s, int16_t x, uint8_t maxSize);

// printf at the largest size that fits (down to 1).
void tPrintFit(int16_t x, int16_t y, uint8_t maxSize, uint16_t color, const char *fmt, ...);

// "[TAG] value" at the largest size that fits. Tag is NOT padded - pass "SD",
// not "SD  ", or you pay for the spaces in width.
void tFieldFit(int16_t x, int16_t y, uint8_t maxSize, const char *tag,
               const char *value, uint16_t valueColor);

// Dim label on its own small line with a large value beneath. Use when the
// value deserves to be big and "[TAG] value" would have to shrink to fit.
// Returns the y coordinate just past the block.
int16_t tStat(int16_t x, int16_t y, const char *label, const char *value,
              uint8_t valueSize, uint16_t valueColor);

// A row of pseudo-random hex, reseeded on `seed` - fake data stream.
void tHexStream(int16_t x, int16_t y, int chars, uint32_t seed, uint16_t color);
