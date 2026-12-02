// BDS SmartDrive 4WD — MPU6050 IMU Manager (чиста логика: калибрация, филтри, детекция).
//
// Оси (монтаж по подразбиране, виж docs/05): X = напред, Y = наляво, Z = нагоре.
// Обхвати: акселерометър ±8 g (4096 LSB/g), жироскоп ±500 °/s (65.5 LSB/(°/s)).
//
// ВАЖНО: Yaw е ОТНОСИТЕЛЕН — интегрира се жироскопът по Z и дрейфува (типично няколко °/min
// след калибрация). Няма магнитометър. Скорост от интегриране на ускорението НЕ се изчислява.
#pragma once
#include <stdint.h>

#include "ProtocolDefs.h"
#include "Settings.h"

namespace bds {

struct ImuRaw {
  int16_t ax = 0, ay = 0, az = 0;
  int16_t gx = 0, gy = 0, gz = 0;
  int16_t temp = 0;
};

class ImuManager {
 public:
  static constexpr float kAccelLsbPerG = 4096.f;
  static constexpr float kGyroLsbPerDps = 65.5f;
  static constexpr uint32_t kStaleMs = 200;
  static constexpr uint8_t kErrorsForFault = 5;
  static constexpr uint32_t kCalibrationMs = 1000;
  static constexpr float kComplementaryAlpha = 0.98f;

  explicit ImuManager(bool enabled) : enabled_(enabled) {}
  bool enabled() const { return enabled_; }
  void configure(const Settings& s);

  // Нова проба (сурови стойности от регистрите 0x3B..0x48).
  void addSample(uint32_t nowMs, const ImuRaw& raw);
  // Грешка в I2C комуникацията (NACK, timeout, грешен WHO_AM_I).
  void reportCommError(uint32_t nowMs);
  void reportIdentityFailure() { identityOk_ = false; }

  proto::SensorStatus status(uint32_t nowMs) const;
  bool calibrated() const { return calibrated_; }
  bool healthy(uint32_t nowMs) const { return status(nowMs) == proto::SensorStatus::OK; }

  // Калибрация (количката трябва да стои неподвижно и хоризонтално).
  void beginCalibration(uint32_t nowMs);
  bool calibrating() const { return calibrating_; }
  // true при приключване; bias[0..5] = gx,gy,gz,ax,ay,az (сурови LSB). ok=false при движение по време на калибрацията.
  bool pollCalibration(uint32_t nowMs, int16_t bias[6], bool& ok);

  // Физически величини (след калибрация)
  float axG() const { return ax_; }
  float ayG() const { return ay_; }
  float azG() const { return az_; }
  float gxDps() const { return gx_; }
  float gyDps() const { return gy_; }
  float gzDps() const { return gz_; }
  float rollDeg() const { return roll_; }
  float pitchDeg() const { return pitch_; }
  float yawDeg() const { return yaw_; }
  float tempC() const { return tempC_; }
  float accelMagnitudeG() const { return mag_; }
  float tiltDeg() const;  // max(|roll|, |pitch|)
  void resetYaw() { yaw_ = 0; }

  // Детекция (обновява се при всяка проба)
  bool tiltWarning() const { return tiltWarn_; }
  bool tiltStop() const { return tiltStop_; }
  bool rollover() const { return rollover_; }
  // Импулсни събития: true еднократно след прочитане.
  bool takeImpact() { bool v = impact_; impact_ = false; return v; }
  bool takeHarshAccel() { bool v = harshAccel_; harshAccel_ = false; return v; }
  bool takeHarshBrake() { bool v = harshBrake_; harshBrake_ = false; return v; }
  uint8_t flags() const;  // proto::ImuFlag битове (тилт, удар и т.н. — текущо/последно)

  // Чисти функции — за тестове
  static float rollFromAccel(float ay, float az);
  static float pitchFromAccel(float ax, float ay, float az);
  static float tempFromRaw(int16_t raw) { return static_cast<float>(raw) / 340.f + 36.53f; }

 private:
  bool enabled_;
  bool identityOk_ = true;
  int16_t bias_[6] = {0, 0, 0, 0, 0, 0};
  bool calibrated_ = false;
  int tiltWarnDeg_ = 20, tiltStopDeg_ = 35, rolloverDeg_ = 60, impactMg_ = 2500, harshMg_ = 450;

  float ax_ = 0, ay_ = 0, az_ = 1, gx_ = 0, gy_ = 0, gz_ = 0;
  float roll_ = 0, pitch_ = 0, yaw_ = 0, tempC_ = 0, mag_ = 1;
  float axLong_ = 0;  // нискочестотно филтрирано надлъжно ускорение
  bool haveSample_ = false;
  uint32_t lastSampleMs_ = 0;
  uint8_t consecutiveErrors_ = 0;
  uint32_t lastErrorMs_ = 0;

  bool tiltWarn_ = false, tiltStop_ = false, rollover_ = false;
  bool impact_ = false, harshAccel_ = false, harshBrake_ = false;
  bool impactSeen_ = false, harshAccelSeen_ = false, harshBrakeSeen_ = false;
  uint8_t harshAccelCount_ = 0, harshBrakeCount_ = 0;

  bool calibrating_ = false;
  uint32_t calStartMs_ = 0;
  double calSum_[6] = {0, 0, 0, 0, 0, 0};
  double calGyroAbsMax_ = 0;
  uint32_t calCount_ = 0;
};

// ---------------------------------------------------------------- DTC
struct FreezeFrame {
  uint32_t uptimeS = 0;
  uint8_t state = 0;
  int8_t leftOut = 0, rightOut = 0;
  uint16_t distanceCm = 0xFFFF;
  int16_t currentMa = 0x7FFF;
  int8_t rollDeg = 127, pitchDeg = 127;  // 127 = N/A
};

struct DtcEntry {
  uint8_t count = 0;
  uint32_t firstS = 0, lastS = 0;
  bool active = false;
  bool latched = false;  // записан и не е изчистен
  bool hasFreeze = false;
  FreezeFrame freeze;
};

class DtcManager {
 public:
  static constexpr uint8_t kSlots = proto::kDtcMax + 1;
  // Връща true, ако кодът е НОВ (не е бил записан досега) — тогава се пази freeze frame.
  bool set(proto::Dtc d, uint32_t uptimeS, const FreezeFrame& ff, bool active = true);
  void setActive(proto::Dtc d, bool active);
  void clearAll();
  const DtcEntry& entry(proto::Dtc d) const { return e_[static_cast<uint8_t>(d)]; }
  const DtcEntry& entry(uint8_t id) const { return e_[id < kSlots ? id : 0]; }
  bool isActive(proto::Dtc d) const { return e_[static_cast<uint8_t>(d)].active; }
  uint8_t count() const;

 private:
  DtcEntry e_[kSlots];
};

}  // namespace bds
