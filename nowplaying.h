// Now Playing state, pushed in over HTTP by a companion script on the Mac.
// Album art is streamed to PSRAM - no SD card involved.
#pragma once

#include <Arduino.h>

#define NP_ART_DIM      160                 // art is resized host-side to this
                                            // (must match ART_DIM in the Mac bridge)
#define NP_ART_PNG_MAX  (96 * 1024)         // upper bound on an incoming PNG

struct NowPlaying {
  char title[64];
  char artist[64];
  char album[64];
  bool playing;
  float position;   // seconds into the track
  float duration;   // seconds total
  uint32_t updated; // millis() of last metadata push
  bool haveArt;
};

const NowPlaying &npState();

// Metadata push. Returns false if the payload was malformed.
bool npSetMeta(const char *title, const char *artist, const char *album,
               bool playing, float position, float duration);

// Album art: buffer up a PNG, then decode it once into an RGB565 buffer.
uint8_t *npArtPngBuffer();          // PSRAM staging buffer, NP_ART_PNG_MAX bytes
void npArtBeginUpload();
bool npArtAppend(const uint8_t *data, size_t len);
bool npArtCommit();                 // decode staged PNG -> RGB565

// Decoded art, or nullptr. Dimensions come back via w/h.
const uint16_t *npArtPixels(int &w, int &h);

// Playback position interpolated from the last push, so the progress bar and
// elapsed time advance smoothly instead of stepping once per update.
float npPosition();

// True once a track has been pushed recently enough to trust.
bool npFresh();
