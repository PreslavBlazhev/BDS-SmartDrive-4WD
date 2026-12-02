#include "Imu.h"

#include <math.h>

namespace bds {

static constexpr float kRadToDeg = 57.2957795f;

float ImuManager::rollFromAccel(float ay, float az) { return atan2f(ay, az) * kRadToDeg; }

float ImuManager::pitchFromAccel(float ax, float ay, float az) {
  return atan2f(-ax, sqrtf(ay * ay + az * az)) * kRadToDeg;
}

void ImuManager::configure(const Settings& s) {
  tiltWarnDeg_ = s.get(proto::Param::IMU_TILT_WARN_DEG);
  tiltStopDeg_ = s.get(proto::Param::IMU_TILT_STOP_DEG);
  rolloverDeg_ = s.get(proto::Param::IMU_ROLLOVER_DEG);
  impactMg_ = s.get(proto::Param::IMU_IMPACT_MG);
  harshMg_ = s.get(proto::Param::IMU_HARSH_MG);
  bias_[0] = s.get(proto::Param::IMU_GYRO_BIAS_X);
  bias_[1] = s.get(proto::Param::IMU_GYRO_BIAS_Y);
  bias_[2] = s.get(proto::Param::IMU_GYRO_BIAS_Z);
  bias_[3] = s.get(proto::Param::IMU_ACCEL_OFF_X);
  bias_[4] = s.get(proto::Param::IMU_ACCEL_OFF_Y);
  bias_[5] = s.get(proto::Param::IMU_ACCEL_OFF_Z);
  calibrated_ = s.get(proto::Param::IMU_CALIBRATED) != 0;
}

float ImuManager::tiltDeg() const {
  const float r = fabsf(roll_), p = fabsf(pitch_);
  return r > p ? r : p;
}

void ImuManager::reportCommError(uint32_t nowMs) {
  if (!enabled_) return;
  if (consecutiveErrors_ < 255) consecutiveErrors_++;
  lastErrorMs_ = nowMs;
}

void ImuManager::addSample(uint32_t nowMs, const ImuRaw& r) {
  if (!enabled_) return;
  consecutiveErrors_ = 0;
  if (calibrating_) {
    const int16_t v[6] = {r.gx, r.gy, r.gz, r.ax, r.ay, r.az};
    for (int i = 0; i < 6; ++i) calSum_[i] += v[i];
    const double g = fabs(static_cast<double>(r.gx)) + fabs(static_cast<double>(r.gy)) + fabs(static_cast<double>(r.gz));
    if (g > calGyroAbsMax_) calGyroAbsMax_ = g;
    calCount_++;
  }
  const float dt = haveSample_ ? static_cast<float>(nowMs - lastSampleMs_) / 1000.f : 0.f;
  lastSampleMs_ = nowMs;

  ax_ = (r.ax - bias_[3]) / kAccelLsbPerG;
  ay_ = (r.ay - bias_[4]) / kAccelLsbPerG;
  az_ = (r.az - bias_[5]) / kAccelLsbPerG;
  gx_ = (r.gx - bias_[0]) / kGyroLsbPerDps;
  gy_ = (r.gy - bias_[1]) / kGyroLsbPerDps;
  gz_ = (r.gz - bias_[2]) / kGyroLsbPerDps;
  tempC_ = tempFromRaw(r.temp);
  mag_ = sqrtf(ax_ * ax_ + ay_ * ay_ + az_ * az_);

  const float accRoll = rollFromAccel(ay_, az_);
  const float accPitch = pitchFromAccel(ax_, ay_, az_);
  if (!haveSample_ || dt <= 0.f || dt > 0.5f) {
    roll_ = accRoll;
    pitch_ = accPitch;
  } else {
    // Комплементарен филтър: жироскопът за бързи промени, акселерометърът срещу дрейфа.
    // При голямо странично ускорение (|a| далеч от 1 g) акселерометърът не е надежден -> повече тежест на жироскопа.
    const float alpha = (mag_ > 0.7f && mag_ < 1.3f) ? kComplementaryAlpha : 0.995f;
    roll_ = alpha * (roll_ + gx_ * dt) + (1.f - alpha) * accRoll;
    pitch_ = alpha * (pitch_ + gy_ * dt) + (1.f - alpha) * accPitch;
    yaw_ += gz_ * dt;  // относителен, дрейфува
    if (yaw_ > 180.f) yaw_ -= 360.f;
    if (yaw_ < -180.f) yaw_ += 360.f;
  }
  haveSample_ = true;

  // Наклон / преобръщане
  const float tilt = tiltDeg();
  tiltWarn_ = tilt >= static_cast<float>(tiltWarnDeg_);
  tiltStop_ = tilt >= static_cast<float>(tiltStopDeg_);
  rollover_ = tilt >= static_cast<float>(rolloverDeg_) || az_ < -0.3f;  // обърната (Z надолу)

  // Удар: голямо отклонение на модула от 1 g
  const bool impactNow = mag_ * 1000.f >= static_cast<float>(impactMg_);
  if (impactNow && !impactSeen_) impact_ = true;
  impactSeen_ = impactNow;

  // Рязко ускорение / спиране: нискочестотно надлъжно ускорение, поне 3 последователни проби
  axLong_ += 0.3f * (ax_ - axLong_);
  const float mg = axLong_ * 1000.f;
  harshAccelCount_ = mg > static_cast<float>(harshMg_) ? (harshAccelCount_ < 255 ? harshAccelCount_ + 1 : 255) : 0;
  harshBrakeCount_ = mg < -static_cast<float>(harshMg_) ? (harshBrakeCount_ < 255 ? harshBrakeCount_ + 1 : 255) : 0;
  const bool ha = harshAccelCount_ >= 3, hb = harshBrakeCount_ >= 3;
  if (ha && !harshAccelSeen_) harshAccel_ = true;
  if (hb && !harshBrakeSeen_) harshBrake_ = true;
  harshAccelSeen_ = ha;
  harshBrakeSeen_ = hb;
}

proto::SensorStatus ImuManager::status(uint32_t nowMs) const {
  using S = proto::SensorStatus;
  if (!enabled_) return S::NOT_INSTALLED;
  if (!identityOk_ || consecutiveErrors_ >= kErrorsForFault) return S::SENSOR_FAULT;
  if (calibrating_) return S::CALIBRATING;
  if (!haveSample_) return S::WAITING;
  if (nowMs - lastSampleMs_ > kStaleMs) return S::STALE;
  return S::OK;
}

uint8_t ImuManager::flags() const {
  uint8_t f = proto::ImuFlag::YAW_RELATIVE;
  if (tiltWarn_) f |= proto::ImuFlag::TILT_WARNING;
  if (tiltStop_) f |= proto::ImuFlag::TILT_STOP;
  if (rollover_) f |= proto::ImuFlag::ROLLOVER;
  if (impactSeen_) f |= proto::ImuFlag::IMPACT;
  if (harshAccelSeen_) f |= proto::ImuFlag::HARSH_ACCEL;
  if (harshBrakeSeen_) f |= proto::ImuFlag::HARSH_BRAKE;
  if (calibrated_) f |= proto::ImuFlag::CALIBRATED;
  return f;
}

void ImuManager::beginCalibration(uint32_t nowMs) {
  calibrating_ = true;
  calStartMs_ = nowMs;
  for (double& v : calSum_) v = 0;
  calGyroAbsMax_ = 0;
  calCount_ = 0;
}

bool ImuManager::pollCalibration(uint32_t nowMs, int16_t bias[6], bool& ok) {
  if (!calibrating_ || nowMs - calStartMs_ < kCalibrationMs) return false;
  calibrating_ = false;
  // Неподвижност: никоя проба не трябва да има > ~15 °/s сумарно въртене.
  ok = calCount_ >= 20 && calGyroAbsMax_ < 15.0 * kGyroLsbPerDps;
  if (!ok) return true;
  for (int i = 0; i < 6; ++i) bias[i] = static_cast<int16_t>(calSum_[i] / calCount_);
  bias[5] = static_cast<int16_t>(bias[5] - static_cast<int16_t>(kAccelLsbPerG));  // Z трябва да показва +1 g
  for (int i = 0; i < 6; ++i) bias_[i] = bias[i];
  calibrated_ = true;
  yaw_ = 0;
  haveSample_ = false;  // ъглите се инициализират наново от акселерометъра
  return true;
}

// ---------------------------------------------------------------- DTC
bool DtcManager::set(proto::Dtc d, uint32_t uptimeS, const FreezeFrame& ff, bool active) {
  const uint8_t i = static_cast<uint8_t>(d);
  if (i == 0 || i >= kSlots) return false;
  DtcEntry& e = e_[i];
  const bool isNew = !e.latched;
  if (isNew) {
    e.firstS = uptimeS;
    e.freeze = ff;
    e.hasFreeze = true;
  }
  if (e.count < 255) e.count++;
  e.lastS = uptimeS;
  e.latched = true;
  e.active = active;
  return isNew;
}

void DtcManager::setActive(proto::Dtc d, bool active) {
  const uint8_t i = static_cast<uint8_t>(d);
  if (i == 0 || i >= kSlots) return;
  e_[i].active = active && e_[i].latched;
}

void DtcManager::clearAll() {
  for (auto& e : e_) e = DtcEntry{};
}

uint8_t DtcManager::count() const {
  uint8_t n = 0;
  for (uint8_t i = 1; i < kSlots; ++i) n += e_[i].latched ? 1 : 0;
  return n;
}

}  // namespace bds
