// QMI8658 6-axis IMU (accelerometer + gyroscope) on the onboard I2C bus.
#pragma once

#include <Arduino.h>

struct ImuSample {
  float ax, ay, az;  // g
  float gx, gy, gz;  // deg/sec
  float tempC;
};

// Returns false if the IMU didn't identify itself.
bool imuBegin();
bool imuRead(ImuSample &out);

// Tilt derived from gravity, in degrees. Handy for orientation / gestures.
void imuTilt(const ImuSample &s, float &pitchDeg, float &rollDeg);
