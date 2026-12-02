#include "Settings.h"

#include <string.h>

#include "Protocol.h"

namespace bds {

using proto::ErrorCode;
using proto::Param;

bool MemorySettingsStore::load(uint8_t* buf, uint16_t len) {
  if (!has_ || len != len_) return false;
  memcpy(buf, data_, len);
  return true;
}

bool MemorySettingsStore::save(const uint8_t* buf, uint16_t len) {
  if (len > sizeof(data_)) return false;
  memcpy(data_, buf, len);
  len_ = len;
  has_ = true;
  saves_++;
  return true;
}

const proto::ParamSpec* findParam(uint8_t id) {
  for (const auto& p : proto::kParams) {
    if (p.id == id) return &p;
  }
  return nullptr;
}

void SettingsManager::loadDefaults() {
  memset(&s_, 0, sizeof(s_));
  for (const auto& p : proto::kParams) s_.v[p.id] = p.def;
}

// Формат на записа: magic u32 | count u8 | values int16[kMaxParamId+1] | crc8
namespace {
constexpr uint16_t kBlobLen = 4 + 1 + (kMaxParamId + 1) * 2 + 1;
}

bool SettingsManager::load() {
  uint8_t buf[kBlobLen];
  if (!store_.load(buf, kBlobLen)) {
    loadDefaults();
    return false;
  }
  uint32_t magic;
  memcpy(&magic, buf, 4);
  if (magic != kMagic || buf[4] != kMaxParamId + 1 || crc8(buf, kBlobLen - 1) != buf[kBlobLen - 1]) {
    loadDefaults();
    return false;
  }
  Settings candidate{};
  memcpy(candidate.v, buf + 5, sizeof(candidate.v));
  if (!validateAll(candidate)) {
    loadDefaults();
    return false;
  }
  s_ = candidate;
  return true;
}

bool SettingsManager::save() {
  uint8_t buf[kBlobLen];
  const uint32_t magic = kMagic;
  memcpy(buf, &magic, 4);
  buf[4] = kMaxParamId + 1;
  memcpy(buf + 5, s_.v, sizeof(s_.v));
  buf[kBlobLen - 1] = crc8(buf, kBlobLen - 1);
  return store_.save(buf, kBlobLen);
}

static bool crossValid(const Settings& s) {
  if (s.obstacleWarnCm() <= s.obstacleStopCm()) return false;
  if (!(s.servoMin() < s.servoCenter() && s.servoCenter() < s.servoMax())) return false;
  if (s.servoPulseMin() >= s.servoPulseMax()) return false;
  if (!(s.get(Param::IMU_TILT_WARN_DEG) < s.get(Param::IMU_TILT_STOP_DEG) &&
        s.get(Param::IMU_TILT_STOP_DEG) < s.get(Param::IMU_ROLLOVER_DEG))) return false;
  if (s.currentWarnMa() >= s.currentLimitMa()) return false;
  return true;
}

ErrorCode SettingsManager::validate(uint8_t id, int16_t value) const {
  const proto::ParamSpec* spec = findParam(id);
  if (!spec) return ErrorCode::UNKNOWN_PARAM;
  if (value < spec->min || value > spec->max) return ErrorCode::OUT_OF_RANGE;
  Settings candidate = s_;
  candidate.v[id] = value;
  if (!crossValid(candidate)) return ErrorCode::INVALID_COMBINATION;
  return ErrorCode::OK;
}

ErrorCode SettingsManager::set(uint8_t id, int16_t value) {
  const ErrorCode e = validate(id, value);
  if (e == ErrorCode::OK) s_.v[id] = value;
  return e;
}

bool SettingsManager::validateAll(const Settings& s) const {
  for (const auto& p : proto::kParams) {
    if (s.v[p.id] < p.min || s.v[p.id] > p.max) return false;
  }
  return crossValid(s);
}

}  // namespace bds
