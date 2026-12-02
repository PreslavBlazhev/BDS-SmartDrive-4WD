#include "Sensors.h"

namespace bds {

// ================================================================ Ultrasonic
float UltrasonicManager::medianOf(const float* v, uint8_t n) {
  if (n == 0) return -1;
  float t[kWindow];
  for (uint8_t i = 0; i < n; ++i) t[i] = v[i];
  for (uint8_t i = 1; i < n; ++i) {  // insertion sort (n <= 5)
    float x = t[i];
    int j = i - 1;
    while (j >= 0 && t[j] > x) {
      t[j + 1] = t[j];
      --j;
    }
    t[j + 1] = x;
  }
  return (n % 2) ? t[n / 2] : (t[n / 2 - 1] + t[n / 2]) / 2.f;
}

void UltrasonicManager::addSample(uint32_t nowMs, float cm) {
  if (!enabled_) return;
  lastSampleMs_ = nowMs;
  samplesSinceReset_++;
  if (cm < 0) {
    if (consecutiveTimeouts_ < 255) consecutiveTimeouts_++;
    return;
  }
  consecutiveTimeouts_ = 0;
  if (cm < kMinCm || cm > kMaxCm) {  // извън обхвата: отхвърля се, не влиза в медианата
    lastOutOfRange_ = true;
    return;
  }
  lastOutOfRange_ = false;
  window_[head_] = cm;
  head_ = (head_ + 1) % kWindow;
  if (count_ < kWindow) count_++;
  median_ = medianOf(window_, count_);
  hasValid_ = true;
  lastValidMs_ = nowMs;
}

void UltrasonicManager::reset() {
  count_ = 0;
  head_ = 0;
  median_ = -1;
  hasValid_ = false;
  consecutiveTimeouts_ = 0;
  lastOutOfRange_ = false;
  samplesSinceReset_ = 0;
}

SensorStatus UltrasonicManager::status(uint32_t nowMs) const {
  if (!enabled_) return SensorStatus::NOT_INSTALLED;
  if (consecutiveTimeouts_ >= kTimeoutsForFailure) return SensorStatus::TIMEOUT;
  if (!hasValid_) return lastOutOfRange_ ? SensorStatus::OUT_OF_RANGE : SensorStatus::WAITING;
  if (nowMs - lastValidMs_ > kStaleMs) {
    return lastOutOfRange_ ? SensorStatus::OUT_OF_RANGE : SensorStatus::STALE;
  }
  return SensorStatus::OK;
}

// ================================================================ ACS712
float CurrentSensorManager::sensitivityMvPerA(int variant) {
  switch (variant) {
    case 1: return 185.f;  // ACS712ELCTR-05B
    case 2: return 100.f;  // ACS712ELCTR-20A
    case 3: return 66.f;   // ACS712ELCTR-30A
    default: return 0.f;
  }
}

float CurrentSensorManager::computeMa(float pinMv, float zeroPinMv, int dividerX1000, int variant) {
  const float sens = sensitivityMvPerA(variant);
  if (sens <= 0.f) return 0.f;
  const float sensorDeltaMv = (pinMv - zeroPinMv) * static_cast<float>(dividerX1000) / 1000.f;
  return sensorDeltaMv / sens * 1000.f;
}

void CurrentSensorManager::configure(const Settings& s) {
  variant_ = s.currentVariant();
  divider_ = s.currentDividerX1000();
  zeroMv_ = s.currentZeroMv();
}

void CurrentSensorManager::addSampleMv(uint32_t nowMs, float pinMv) {
  if (!enabled_) return;
  if (!haveSample_) {
    pinMvFiltered_ = pinMv;
    haveSample_ = true;
  } else {
    pinMvFiltered_ += 0.2f * (pinMv - pinMvFiltered_);  // EMA филтър
  }
  lastSampleMs_ = nowMs;
  if (calibrating_) {
    calSum_ += pinMv;
    calCount_++;
  }
  if (variant_ != 0 && zeroMv_ != 0) {
    currentMa_ = computeMa(pinMvFiltered_, static_cast<float>(zeroMv_), divider_, variant_);
    avgMa_ += 0.02f * (currentMa_ - avgMa_);
    const float a = currentMa_ < 0 ? -currentMa_ : currentMa_;
    if (a > peakMa_) peakMa_ = a;
  }
}

SensorStatus CurrentSensorManager::status(uint32_t nowMs) const {
  if (!enabled_) return SensorStatus::NOT_INSTALLED;
  if (!haveSample_) return SensorStatus::WAITING;
  if (nowMs - lastSampleMs_ > 500) return SensorStatus::STALE;
  if (pinMvFiltered_ > 3200.f || pinMvFiltered_ < 20.f) return SensorStatus::SENSOR_FAULT;  // извън разумния диапазон
  if (variant_ == 0 || zeroMv_ == 0) return SensorStatus::NOT_CALIBRATED;
  return SensorStatus::OK;
}

int16_t CurrentSensorManager::currentMa(uint32_t nowMs) const {
  if (status(nowMs) != SensorStatus::OK) return static_cast<int16_t>(proto::Special::CURRENT_NA);
  float c = currentMa_;
  if (c > 32000) c = 32000;
  if (c < -32000) c = -32000;
  return static_cast<int16_t>(c);
}

void CurrentSensorManager::beginZeroCalibration(uint32_t nowMs) {
  calibrating_ = true;
  calStartMs_ = nowMs;
  calSum_ = 0;
  calCount_ = 0;
}

bool CurrentSensorManager::pollZeroCalibration(uint32_t nowMs, int16_t& zeroMvOut) {
  if (!calibrating_ || nowMs - calStartMs_ < 500) return false;
  calibrating_ = false;
  if (calCount_ < 5) return false;
  float z = static_cast<float>(calSum_ / calCount_);
  if (z < 1.f) z = 1.f;  // 0 означава "некалибриран"
  if (z > 3300.f) z = 3300.f;
  zeroMvOut = static_cast<int16_t>(z + 0.5f);
  zeroMv_ = zeroMvOut;
  peakMa_ = 0;
  avgMa_ = 0;
  return true;
}

// ================================================================ Servo
bool ServoController::begin(const Settings& s) {
  configure(s);
  current_ = static_cast<float>(center_);
  target_ = center_;
  if (!enabled_ || hal_ == nullptr) return enabled_ ? false : true;
  // 50 Hz, 16 бита: 20000 us период.
  if (!hal_->pwmSetup(channel_, 50, 16, pin_)) return false;
  writePulse();
  return true;
}

void ServoController::configure(const Settings& s) {
  min_ = s.servoMin();
  max_ = s.servoMax();
  center_ = s.servoCenter();
  pulseMin_ = s.servoPulseMin();
  pulseMax_ = s.servoPulseMax();
  if (target_ < min_) target_ = min_;
  if (target_ > max_) target_ = max_;
}

uint16_t ServoController::pulseForAngle(int deg) const {
  if (deg < 0) deg = 0;
  if (deg > 180) deg = 180;
  // Линейно: 0° -> pulseMin, 180° -> pulseMax (калибрира се чрез SERVO_PULSE_*).
  return static_cast<uint16_t>(pulseMin_ + (static_cast<long>(pulseMax_ - pulseMin_) * deg) / 180);
}

void ServoController::writePulse() {
  if (!enabled_ || hal_ == nullptr) return;
  hal_->pwmWrite(channel_, static_cast<float>(pulseForAngle(angle())) / 20000.f);
}

bool ServoController::setAngle(int deg) {
  if (deg < min_ || deg > max_) return false;
  target_ = deg;
  return true;
}

void ServoController::startScan(uint32_t nowMs) {
  scanning_ = true;
  finished_ = false;
  scanDir_ = 1;
  passes_ = 0;
  target_ = min_;
  settling_ = false;
  pointTaken_ = false;
  settleStartMs_ = nowMs;
}

void ServoController::stopScan() {
  if (scanning_) finished_ = true;
  scanning_ = false;
  settling_ = false;
  target_ = center_;
}

bool ServoController::update(uint32_t nowMs, bool freshMeasurementAvailable) {
  float dt = haveTime_ ? static_cast<float>(nowMs - lastMs_) / 1000.f : 0.f;
  if (dt > 0.1f) dt = 0.1f;
  lastMs_ = nowMs;
  haveTime_ = true;

  const float step = kSlewDegPerS * dt;
  const float t = static_cast<float>(target_);
  if (current_ < t) current_ = (t - current_ <= step) ? t : current_ + step;
  else if (current_ > t) current_ = (current_ - t <= step) ? t : current_ - step;
  writePulse();

  if (!scanning_) return false;
  if (!atTarget()) {
    settling_ = false;
    return false;
  }
  if (!settling_) {
    settling_ = true;
    pointTaken_ = false;
    settleStartMs_ = nowMs;
    return false;
  }
  if (!pointTaken_ && nowMs - settleStartMs_ >= kSettleMs && freshMeasurementAvailable) {
    pointTaken_ = true;
    return true;  // извикващият записва точката, после вика update отново
  }
  if (pointTaken_ || nowMs - settleStartMs_ >= kSettleMs * 3) {
    // следваща позиция
    int next = target_ + scanDir_ * kScanStepDeg;
    if (next > max_ || next < min_) {
      passes_++;
      if (passes_ >= 2) {  // напред и обратно -> край
        stopScan();
        return false;
      }
      scanDir_ = -scanDir_;
      next = target_ + scanDir_ * kScanStepDeg;
    }
    if (next > max_) next = max_;
    if (next < min_) next = min_;
    target_ = next;
    settling_ = false;
  }
  return false;
}

}  // namespace bds
