// BDS SmartDrive 4WD — Persistent Settings Manager.
// Стойностите се пазят като масив int16 по ID на параметъра (виж protocol/protocol.json -> configParams).
#pragma once
#include <stdint.h>

#include "ProtocolDefs.h"

namespace bds {

constexpr uint8_t kMaxParamId = 48;

struct Settings {
  int16_t v[kMaxParamId + 1];

  int16_t get(proto::Param p) const { return v[static_cast<uint8_t>(p)]; }
  void set(proto::Param p, int16_t value) { v[static_cast<uint8_t>(p)] = value; }

  int maxSpeed() const { return get(proto::Param::MAX_SPEED); }
  int accelRate() const { return get(proto::Param::ACCEL_RATE); }
  int decelRate() const { return get(proto::Param::DECEL_RATE); }
  int trim() const { return get(proto::Param::TRIM); }
  bool invertLeft() const { return get(proto::Param::INVERT_LEFT) != 0; }
  bool invertRight() const { return get(proto::Param::INVERT_RIGHT) != 0; }
  int minEffective() const { return get(proto::Param::MIN_EFFECTIVE); }
  bool obstacleProtection() const { return get(proto::Param::OBSTACLE_PROTECTION) != 0; }
  int obstacleStopCm() const { return get(proto::Param::OBSTACLE_STOP_CM); }
  int obstacleWarnCm() const { return get(proto::Param::OBSTACLE_WARN_CM); }
  int servoMin() const { return get(proto::Param::SERVO_MIN_ANGLE); }
  int servoMax() const { return get(proto::Param::SERVO_MAX_ANGLE); }
  int servoCenter() const { return get(proto::Param::SERVO_CENTER); }
  int servoPulseMin() const { return get(proto::Param::SERVO_PULSE_MIN_US); }
  int servoPulseMax() const { return get(proto::Param::SERVO_PULSE_MAX_US); }
  int currentVariant() const { return get(proto::Param::CURRENT_VARIANT); }
  int currentDividerX1000() const { return get(proto::Param::CURRENT_DIVIDER_X1000); }
  int currentZeroMv() const { return get(proto::Param::CURRENT_ZERO_MV); }
  int watchdogMs() const { return get(proto::Param::WATCHDOG_MS); }
  int directionDelayMs() const { return get(proto::Param::DIRECTION_DELAY_MS); }
  bool imuProtection() const { return get(proto::Param::IMU_PROTECTION) != 0; }
  bool currentProtection() const { return get(proto::Param::CURRENT_PROTECTION) != 0; }
  int currentWarnMa() const { return get(proto::Param::CURRENT_WARN_MA); }
  int currentLimitMa() const { return get(proto::Param::CURRENT_LIMIT_MA); }
  int obstacleWarnSpeed() const { return get(proto::Param::OBSTACLE_WARN_SPEED); }
};

// Хранилище (ESP32: NVS/Preferences; тестове: памет).
class ISettingsStore {
 public:
  virtual ~ISettingsStore() = default;
  virtual bool load(uint8_t* buf, uint16_t len) = 0;
  virtual bool save(const uint8_t* buf, uint16_t len) = 0;
};

class MemorySettingsStore : public ISettingsStore {
 public:
  bool load(uint8_t* buf, uint16_t len) override;
  bool save(const uint8_t* buf, uint16_t len) override;
  bool hasData() const { return has_; }
  void corrupt() { if (has_) data_[5] ^= 0x5A; }
  uint32_t saveCount() const { return saves_; }

 private:
  uint8_t data_[256] = {};
  uint16_t len_ = 0;
  bool has_ = false;
  uint32_t saves_ = 0;
};

const proto::ParamSpec* findParam(uint8_t id);

class SettingsManager {
 public:
  explicit SettingsManager(ISettingsStore& store) : store_(store) { loadDefaults(); }

  void loadDefaults();
  // Зарежда от хранилището. false = липсващи/повредени данни -> заредени са стойностите по подразбиране.
  bool load();
  bool save();

  // Проверка на единичен параметър + кръстосани ограничения. Не променя състоянието.
  proto::ErrorCode validate(uint8_t id, int16_t value) const;
  // Валидира и прилага (без запис). OK при успех.
  proto::ErrorCode set(uint8_t id, int16_t value);
  bool validateAll(const Settings& s) const;

  const Settings& get() const { return s_; }
  int16_t value(uint8_t id) const { return s_.v[id]; }

 private:
  static constexpr uint32_t kMagic = 0xBD5D4002u;  // v1.1: нови параметри (IMU, ток)
  ISettingsStore& store_;
  Settings s_{};
};

}  // namespace bds
