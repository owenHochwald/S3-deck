// Motion - live QMI8658 accelerometer/gyro readout with a tilt bubble.
#include "apps.h"
#include "ui.h"
#include "imu.h"

class Motion : public App {
 public:
  const char *name() const override { return "MOTION"; }

  void onEnter() override { last_ = 0; }

  bool render() override {
    uint32_t now = millis();
    if (last_ != 0 && (now - last_) < 50) return false;  // 20fps
    last_ = now;

    gfx->fillScreen(C_BLACK);
    tPrint(8, 6, 1, C_PHOS_MID, "root@esp32-s3");
    tPrint(8 + 13 * 6, 6, 1, C_PHOS_DARK, ":~$ motion");
    tRule(20, C_PHOS_DARK);

    ImuSample s;
    if (!imuRead(s)) {
      tPrint(8, 140, 2, C_ALERT, "IMU OFFLINE");
      tCorners(C_PHOS_DARK);
      tScanlines();
      return true;
    }

    char v[24];
    int16_t y = 32;

    tPrint(8, y, 2, C_AMBER, "ACCEL g"); y += 24;
    snprintf(v, sizeof(v), "%+.2f", s.ax); tField(8, y, 2, "X", v, C_PHOS_MID); y += 20;
    snprintf(v, sizeof(v), "%+.2f", s.ay); tField(8, y, 2, "Y", v, C_PHOS_MID); y += 20;
    snprintf(v, sizeof(v), "%+.2f", s.az); tField(8, y, 2, "Z", v, C_PHOS_MID); y += 26;

    tPrint(8, y, 2, C_AMBER, "GYRO d/s"); y += 24;
    snprintf(v, sizeof(v), "%+.0f", s.gx); tField(8, y, 2, "X", v, C_PHOS_MID); y += 20;
    snprintf(v, sizeof(v), "%+.0f", s.gy); tField(8, y, 2, "Y", v, C_PHOS_MID); y += 20;
    snprintf(v, sizeof(v), "%+.0f", s.gz); tField(8, y, 2, "Z", v, C_PHOS_MID); y += 26;

    // Tilt bubble: a crosshair the board's orientation pushes around.
    float pitch, roll;
    imuTilt(s, pitch, roll);
    const int16_t cx = gfx->width() / 2, cy = 268, r = 34;
    gfx->drawCircle(cx, cy, r, C_PHOS_DARK);
    gfx->drawCircle(cx, cy, r / 2, C_PHOS_DARK);
    gfx->drawFastHLine(cx - r, cy, 2 * r, C_PHOS_DARK);
    gfx->drawFastVLine(cx, cy - r, 2 * r, C_PHOS_DARK);

    float bx = constrain(roll / 90.0f, -1.0f, 1.0f) * r;
    float by = constrain(pitch / 90.0f, -1.0f, 1.0f) * r;
    gfx->fillCircle(cx + (int16_t)bx, cy - (int16_t)by, 5, C_PHOS);

    snprintf(v, sizeof(v), "P%+.0f R%+.0f", pitch, roll);
    tPrint(8, 308, 1, C_PHOS_DARK, "%s  %.1fC", v, s.tempC);

    tCorners(C_PHOS_DARK);
    tScanlines();
    return true;
  }

 private:
  uint32_t last_ = 0;
};

App *makeMotion() { return new Motion(); }
