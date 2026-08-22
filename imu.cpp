#include "imu.h"
#include "board.h"
#include <Wire.h>

// --- QMI8658 register map (subset) -----------------------------------------
#define REG_WHO_AM_I 0x00
#define REG_CTRL1    0x02
#define REG_CTRL2    0x03   // accelerometer: full-scale + ODR
#define REG_CTRL3    0x04   // gyroscope: full-scale + ODR
#define REG_CTRL7    0x08   // enable bits
#define REG_TEMP_L   0x33
#define REG_AX_L     0x35   // 12 bytes: ax, ay, az, gx, gy, gz (LE int16)

#define WHO_AM_I_VALUE 0x05

// Full-scale selections below: accel +/-8g, gyro +/-512 dps.
static const float kAccelLsbPerG   = 4096.0f;
static const float kGyroLsbPerDps  = 64.0f;

static bool s_ready = false;

static bool wr(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(IMU_ADDR);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

static bool rd(uint8_t reg, uint8_t *buf, size_t n) {
  Wire.beginTransmission(IMU_ADDR);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  if (Wire.requestFrom((int)IMU_ADDR, (int)n) != (int)n) return false;
  for (size_t i = 0; i < n; i++) buf[i] = Wire.read();
  return true;
}

bool imuBegin() {
  uint8_t who = 0;
  if (!rd(REG_WHO_AM_I, &who, 1) || who != WHO_AM_I_VALUE) {
    Serial.printf("[imu] WHO_AM_I = 0x%02X (expected 0x%02X)\n", who, WHO_AM_I_VALUE);
    s_ready = false;
    return false;
  }

  wr(REG_CTRL1, 0x60);  // address auto-increment, little-endian
  wr(REG_CTRL7, 0x00);  // disable both sensors while configuring
  wr(REG_CTRL2, 0x23);  // accel: +/-8g, ~235Hz ODR
  wr(REG_CTRL3, 0x53);  // gyro:  +/-512dps, ~235Hz ODR
  wr(REG_CTRL7, 0x03);  // enable accel + gyro
  delay(20);

  s_ready = true;
  Serial.println("[imu] QMI8658 initialised");
  return true;
}

bool imuRead(ImuSample &out) {
  if (!s_ready) return false;

  uint8_t b[12];
  if (!rd(REG_AX_L, b, sizeof(b))) return false;

  auto i16 = [](uint8_t lo, uint8_t hi) -> int16_t {
    return (int16_t)((uint16_t)lo | ((uint16_t)hi << 8));
  };

  out.ax = i16(b[0], b[1]) / kAccelLsbPerG;
  out.ay = i16(b[2], b[3]) / kAccelLsbPerG;
  out.az = i16(b[4], b[5]) / kAccelLsbPerG;
  out.gx = i16(b[6], b[7]) / kGyroLsbPerDps;
  out.gy = i16(b[8], b[9]) / kGyroLsbPerDps;
  out.gz = i16(b[10], b[11]) / kGyroLsbPerDps;

  uint8_t t[2];
  out.tempC = rd(REG_TEMP_L, t, 2) ? (i16(t[0], t[1]) / 256.0f) : 0.0f;
  return true;
}

void imuTilt(const ImuSample &s, float &pitchDeg, float &rollDeg) {
  pitchDeg = atan2f(-s.ax, sqrtf(s.ay * s.ay + s.az * s.az)) * 57.2957795f;
  rollDeg  = atan2f(s.ay, s.az) * 57.2957795f;
}
