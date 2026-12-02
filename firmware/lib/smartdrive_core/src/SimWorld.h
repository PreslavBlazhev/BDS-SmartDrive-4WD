// BDS SmartDrive 4WD — опростен виртуален свят за профила SIMULATION (ESP32 без мотори) и тестовете.
// ВСИЧКИ стойности оттук са СИМУЛИРАНИ и се маркират като такива в телеметрията (flag SIMULATED).
#pragma once
#include <math.h>
#include <stdint.h>

namespace bds {

class SimWorld {
 public:
  // Правоъгълна стая 3 x 2 m с една кутия-препятствие.
  float x = 1.0f, y = 1.0f, heading = 0.0f;  // m, m, rad (0 = +X)
  float batteryV = 6.0f;
  bool sensorFailure = false;

  static constexpr float kMaxSpeedMps = 0.6f;  // приблизително за TT мотори (неизмерено!)
  static constexpr float kTrackM = 0.13f;

  void step(float leftPct, float rightPct, float dtS) {
    const float vl = leftPct / 100.f * kMaxSpeedMps;
    const float vr = rightPct / 100.f * kMaxSpeedMps;
    const float v = (vl + vr) / 2.f;
    const float w = (vr - vl) / kTrackM * 0.5f;  // приплъзване при skid steering (груба оценка)
    heading += w * dtS;
    float nx = x + v * cosf(heading) * dtS;
    float ny = y + v * sinf(heading) * dtS;
    if (!blocked(nx, ny)) {
      x = nx;
      y = ny;
    }
    const float load = (fabsf(leftPct) + fabsf(rightPct)) / 200.f;
    batteryV -= load * 0.00002f * dtS * 1000.f;
    if (batteryV < 4.4f) batteryV = 4.4f;
  }

  // Разстояние в cm по посока heading + servoOffsetRad; <0 = timeout.
  float rangeCm(float servoOffsetRad) const {
    if (sensorFailure) return -1.f;
    const float a = heading + servoOffsetRad;
    const float dx = cosf(a), dy = sinf(a);
    for (float d = 0.02f; d < 4.0f; d += 0.01f) {
      if (blocked(x + dx * d, y + dy * d)) return d * 100.f;
    }
    return -1.f;  // извън обхват -> няма ехо
  }

  // Симулиран ток (mA) — груба оценка, не е измерване.
  static float currentMa(float leftPct, float rightPct) {
    return 120.f + (fabsf(leftPct) + fabsf(rightPct)) * 4.f;
  }

 private:
  static bool blocked(float px, float py) {
    if (px < 0.05f || px > 2.95f || py < 0.05f || py > 1.95f) return true;
    if (px > 2.0f && px < 2.3f && py > 0.8f && py < 1.2f) return true;
    return false;
  }
};

}  // namespace bds
