#include "MotorController.h"

namespace bds {

static int8_t sgn(float v) { return v > 0.f ? 1 : (v < 0.f ? -1 : 0); }
static float fabsf_(float v) { return v < 0 ? -v : v; }

void MotorController::configure(const Settings& s) {
  maxSpeed_ = s.maxSpeed();
  trim_ = s.trim();
  minEff_ = s.minEffective();
  accel_ = static_cast<float>(s.accelRate());
  decel_ = static_cast<float>(s.decelRate());
  invert_[0] = s.invertLeft();
  invert_[1] = s.invertRight();
  dirDelayMs_ = static_cast<uint16_t>(s.directionDelayMs());
}

float MotorController::applyMaxAndTrim(int cmd, Side side, int maxSpeed, int trim) {
  if (cmd > 100) cmd = 100;
  if (cmd < -100) cmd = -100;
  float v = static_cast<float>(cmd) * static_cast<float>(maxSpeed) / 100.f;
  // trim > 0: намалява дясната страна; trim < 0: намалява лявата страна.
  if (trim > 0 && side == Side::RIGHT) v *= (100.f - static_cast<float>(trim)) / 100.f;
  if (trim < 0 && side == Side::LEFT) v *= (100.f + static_cast<float>(trim)) / 100.f;
  return v;
}

float MotorController::applyMinEffective(float pct, int minEffective) {
  const float a = fabsf_(pct);
  if (a < 0.5f) return 0.f;
  const float scaled = static_cast<float>(minEffective) + a * (100.f - static_cast<float>(minEffective)) / 100.f;
  return pct > 0 ? scaled : -scaled;
}

void MotorController::setTargets(int left, int right, bool brakeOnZero) {
  target_[0] = applyMaxAndTrim(left, Side::LEFT, maxSpeed_, trim_);
  target_[1] = applyMaxAndTrim(right, Side::RIGHT, maxSpeed_, trim_);
  brakeOnZero_ = brakeOnZero;
}

void MotorController::enable() {
  enabled_ = true;
  driver_.setEnabled(true);
}

void MotorController::cutOutputs() {
  for (int i = 0; i < 2; ++i) {
    target_[i] = 0;
    if (out_[i] != 0.f) {
      lastSign_[i] = sgn(out_[i]);
    }
    out_[i] = 0;
    applied_[i] = 0;
    dirWait_[i] = false;
  }
  enabled_ = false;
  driver_.drive(Side::LEFT, 0, false);
  driver_.drive(Side::RIGHT, 0, false);
  driver_.setEnabled(false);
}

void MotorController::emergencyStop() {
  for (int i = 0; i < 2; ++i) {
    target_[i] = 0;
    out_[i] = 0;
    applied_[i] = 0;
    dirWait_[i] = false;
    lastSign_[i] = 0;
  }
  enabled_ = false;
  driver_.safeState();  // драйвер-специфично безопасно състояние, без рампа
}

bool MotorController::isIdle() const {
  return out_[0] == 0.f && out_[1] == 0.f && target_[0] == 0.f && target_[1] == 0.f;
}

void MotorController::stepSide(int i, float dtS, uint32_t nowMs) {
  float& out = out_[i];
  const float tgt = target_[i];
  const int8_t tSign = sgn(tgt);
  const int8_t oSign = sgn(out);

  if (oSign != 0 && tSign != 0 && tSign != oSign) {
    // Смяна на посоката: първо забавяне до нула.
    const float step = decel_ * dtS;
    out = (fabsf_(out) <= step) ? 0.f : out - oSign * step;
    if (out == 0.f) {
      lastSign_[i] = oSign;
      zeroSince_[i] = nowMs;
    }
    dirWait_[i] = true;
    return;
  }

  if (oSign == 0) {
    if (tSign == 0) {
      dirWait_[i] = false;
      return;
    }
    // Тръгване от нула: ако посоката е обратна на последната, изчакваме dirDelay.
    if (lastSign_[i] != 0 && tSign != lastSign_[i] && (nowMs - zeroSince_[i]) < dirDelayMs_) {
      dirWait_[i] = true;
      return;
    }
    dirWait_[i] = false;
    const float step = accel_ * dtS;
    out = (fabsf_(tgt) <= step) ? tgt : tSign * step;
    return;
  }

  // Същата посока (или цел 0): ускорение или забавяне към целта.
  dirWait_[i] = false;
  const float diff = tgt - out;
  const bool speedingUp = fabsf_(tgt) > fabsf_(out);
  const float step = (speedingUp ? accel_ : decel_) * dtS;
  if (fabsf_(diff) <= step) {
    out = tgt;
  } else {
    out += (diff > 0 ? step : -step);
  }
  if (out == 0.f) {
    lastSign_[i] = oSign;
    zeroSince_[i] = nowMs;
  }
}

void MotorController::update(uint32_t nowMs) {
  float dtS = 0.f;
  if (haveTime_) dtS = static_cast<float>(nowMs - lastMs_) / 1000.f;
  if (dtS > 0.1f) dtS = 0.1f;  // защита при прескочени цикли: не правим голям скок
  lastMs_ = nowMs;
  haveTime_ = true;

  if (!enabled_) {
    out_[0] = out_[1] = 0;
    applied_[0] = applied_[1] = 0;
    return;
  }
  for (int i = 0; i < 2; ++i) {
    stepSide(i, dtS, nowMs);
    float phys = applyMinEffective(out_[i], minEff_);
    const float cap = static_cast<float>(hardLimit_);
    if (phys > cap) phys = cap;
    if (phys < -cap) phys = -cap;
    if (invert_[i]) phys = -phys;
    applied_[i] = phys;
  }
  const bool brake = brakeOnZero_ && driver_.supportsBrake();
  driver_.drive(Side::LEFT, applied_[0], brake && applied_[0] == 0.f);
  driver_.drive(Side::RIGHT, applied_[1], brake && applied_[1] == 0.f);
}

}  // namespace bds
