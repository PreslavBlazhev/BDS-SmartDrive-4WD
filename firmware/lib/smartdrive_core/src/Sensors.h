// BDS SmartDrive 4WD — Ultrasonic Sensor Manager, Current Sensor Manager, Servo Controller.
// Чиста логика (филтри, валидиране, калибрация). Хардуерното четене е в firmware/src.
#pragma once
#include <stdint.h>

#include "Hal.h"
#include "ProtocolDefs.h"
#include "Settings.h"

namespace bds {

using proto::SensorStatus;

// ---------------------------------------------------------------- HC-SR04
class UltrasonicManager {
 public:
  static constexpr float kMinCm = 2.0f;
  static constexpr float kMaxCm = 400.0f;
  static constexpr uint32_t kStaleMs = 300;
  static constexpr uint8_t kWindow = 5;
  static constexpr uint8_t kTimeoutsForFailure = 5;

  explicit UltrasonicManager(bool enabled) : enabled_(enabled) {}
  bool enabled() const { return enabled_; }

  // cm < 0 означава timeout (няма ехо).
  void addSample(uint32_t nowMs, float cm);
  void reset();  // при завъртане на сервото — старите проби са за друга посока

  SensorStatus status(uint32_t nowMs) const;
  // Медиана на последните валидни проби в сантиметри (или -1).
  float distanceCm() const { return median_; }
  uint32_t lastValidMs() const { return lastValidMs_; }
  uint32_t ageMs(uint32_t nowMs) const { return hasValid_ ? nowMs - lastValidMs_ : 0xFFFFFFFFu; }
  bool hasFresh(uint32_t nowMs) const { return status(nowMs) == SensorStatus::OK; }
  uint32_t samplesSinceReset() const { return samplesSinceReset_; }

  static float medianOf(const float* v, uint8_t n);

 private:
  bool enabled_;
  float window_[kWindow] = {};
  uint8_t count_ = 0;
  uint8_t head_ = 0;
  float median_ = -1;
  bool hasValid_ = false;
  uint32_t lastValidMs_ = 0;
  uint32_t lastSampleMs_ = 0;
  uint8_t consecutiveTimeouts_ = 0;
  bool lastOutOfRange_ = false;
  uint32_t samplesSinceReset_ = 0;
};

// ---------------------------------------------------------------- ACS712
class CurrentSensorManager {
 public:
  explicit CurrentSensorManager(bool enabled) : enabled_(enabled) {}
  bool enabled() const { return enabled_; }
  void configure(const Settings& s);

  // mV, измерени на ADC извода на ESP32 (след делителя на напрежение).
  void addSampleMv(uint32_t nowMs, float pinMv);
  SensorStatus status(uint32_t nowMs) const;
  // Ток в mA (филтриран) или proto::Special::CURRENT_NA.
  int16_t currentMa(uint32_t nowMs) const;
  int16_t peakMa() const { return static_cast<int16_t>(peakMa_); }
  int16_t averageMa() const { return static_cast<int16_t>(avgMa_); }
  void resetPeak() { peakMa_ = 0; }
  float lastPinMv() const { return pinMvFiltered_; }

  // Калибрация на нулата: среднo на ADC при изключени мотори.
  void beginZeroCalibration(uint32_t nowMs);
  bool calibrating() const { return calibrating_; }
  // true, когато калибрацията е приключила; zeroMvOut = измерената стойност.
  bool pollZeroCalibration(uint32_t nowMs, int16_t& zeroMvOut);

  static float sensitivityMvPerA(int variant);  // 1=5A 185, 2=20A 100, 3=30A 66
  static float computeMa(float pinMv, float zeroPinMv, int dividerX1000, int variant);

 private:
  bool enabled_;
  int variant_ = 0;
  int divider_ = 1500;
  int zeroMv_ = 0;
  float pinMvFiltered_ = 0;
  bool haveSample_ = false;
  uint32_t lastSampleMs_ = 0;
  float currentMa_ = 0;
  float avgMa_ = 0;
  float peakMa_ = 0;
  bool calibrating_ = false;
  uint32_t calStartMs_ = 0;
  double calSum_ = 0;
  uint32_t calCount_ = 0;
};

// ---------------------------------------------------------------- SG90
class ServoController {
 public:
  ServoController(IHal* hal, bool enabled, int8_t pin, uint8_t pwmChannel)
      : hal_(hal), enabled_(enabled), pin_(pin), channel_(pwmChannel) {}
  bool enabled() const { return enabled_; }
  bool begin(const Settings& s);
  void configure(const Settings& s);

  // Ръчен ъгъл. false ако е извън конфигурираните граници.
  bool setAngle(int deg);
  void center() { setAngle(center_); }
  int angle() const { return static_cast<int>(current_ + 0.5f); }
  int targetAngle() const { return target_; }
  bool atTarget() const { return angle() == target_; }
  bool isForward(int toleranceDeg = 10) const {
    const int d = angle() - center_;
    return (d < 0 ? -d : d) <= toleranceDeg && atTarget();
  }

  // Radar scan state machine.
  void startScan(uint32_t nowMs);
  void stopScan();  // спира и връща в центъра
  bool scanning() const { return scanning_; }
  // Вика се периодично. Връща true, когато е време за запис на точка (ъгъл = angle()).
  bool update(uint32_t nowMs, bool freshMeasurementAvailable);
  bool scanJustFinished() { bool f = finished_; finished_ = false; return f; }
  uint32_t settleStartedMs() const { return settleStartMs_; }

  static constexpr int kScanStepDeg = 15;
  static constexpr uint32_t kSettleMs = 250;
  static constexpr float kSlewDegPerS = 180.f;

  uint16_t pulseForAngle(int deg) const;

 private:
  void writePulse();
  IHal* hal_;
  bool enabled_;
  int8_t pin_;
  uint8_t channel_;
  int min_ = 30, max_ = 150, center_ = 90, pulseMin_ = 1000, pulseMax_ = 2000;
  float current_ = 90;
  int target_ = 90;
  uint32_t lastMs_ = 0;
  bool haveTime_ = false;
  bool scanning_ = false;
  bool finished_ = false;
  int scanDir_ = 1;
  uint32_t settleStartMs_ = 0;
  bool settling_ = false;
  bool pointTaken_ = false;
  uint8_t passes_ = 0;
};

}  // namespace bds
