#include "gesture.h"
#include "imu.h"
#include "board.h"

// A tap shows up as a short, sharp spike in total acceleration away from the
// 1g resting magnitude. Two spikes inside the window is a double-tap.
static const float kTapThreshold   = 0.55f;   // g above/below rest
static const uint32_t kTapDebounce = 120;     // ignore ringing after a hit
static const uint32_t kPairWindow  = 450;     // max gap between the two taps
static const uint32_t kSampleMs    = 12;

// Idle detection uses a much gentler threshold: real handling always jitters
// more than a board sitting on a desk.
static const float kMotionEpsilon = 0.06f;

static uint32_t s_lastSample = 0;
static uint32_t s_lastTap = 0;
static uint32_t s_pendingTap = 0;
static uint32_t s_lastMotion = 0;
static float s_restMag = 1.0f;

void gestureNudge() { s_lastMotion = millis(); }

bool gestureDoubleTap() {
  uint32_t now = millis();
  if (now - s_lastSample < kSampleMs) return false;
  s_lastSample = now;

  ImuSample s;
  if (!imuRead(s)) return false;

  float mag = sqrtf(s.ax * s.ax + s.ay * s.ay + s.az * s.az);

  // Slow-moving baseline so orientation changes don't count as taps.
  s_restMag += (mag - s_restMag) * 0.05f;
  float delta = fabsf(mag - s_restMag);

  if (delta > kMotionEpsilon) s_lastMotion = now;

  if (delta < kTapThreshold) return false;
  if (now - s_lastTap < kTapDebounce) return false;
  s_lastTap = now;

  if (s_pendingTap != 0 && (now - s_pendingTap) < kPairWindow) {
    s_pendingTap = 0;
    s_lastMotion = now;
    return true;
  }
  s_pendingTap = now;
  return false;
}

bool gestureIsIdle(uint32_t idleMs) {
  if (s_lastMotion == 0) s_lastMotion = millis();
  return (millis() - s_lastMotion) > idleMs;
}
