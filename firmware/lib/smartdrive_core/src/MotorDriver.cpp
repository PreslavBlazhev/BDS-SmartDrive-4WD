#include "MotorDriver.h"

#include <initializer_list>

namespace bds {

static float clampPct(float p) { return p > 100.f ? 100.f : (p < -100.f ? -100.f : p); }

void VirtualMotorDriver::drive(Side side, float percent, bool brake) {
  const int i = static_cast<int>(side);
  last_[i] = enabled_ ? clampPct(percent) : 0.f;
  brake_[i] = enabled_ && brake && percent == 0.f;
}

// ---------------------------------------------------------------- base
float PhysicalDriverBase::clampDuty(float percent) {
  float d = percent < 0 ? -percent : percent;
  if (d > 100.f) d = 100.f;
  return d / 100.f;
}

void PhysicalDriverBase::writeEnable(bool en) {
  if (pins_.enable == kNoPin) return;
  const bool level = pins_.enableActiveHigh ? en : !en;
  hal_.digitalOut(pins_.enable, level);
}

// ---------------------------------------------------------------- TB6612FNG
bool Tb6612Driver::begin() {
  // Първо standby (ако има), после всички линии в LOW.
  if (pins_.enable != kNoPin) {
    hal_.pinOutput(pins_.enable);
    writeEnable(false);
  }
  for (Side s : {Side::LEFT, Side::RIGHT}) {
    const auto& c = ch(s);
    if (c.a == kNoPin || c.b == kNoPin || c.pwm == kNoPin) return false;
    hal_.pinOutput(c.a);
    hal_.pinOutput(c.b);
    hal_.digitalOut(c.a, false);
    hal_.digitalOut(c.b, false);
    if (!hal_.pwmSetup(c.pwmChannelA, pins_.pwmFrequencyHz, pins_.pwmResolutionBits, c.pwm)) return false;
    hal_.pwmWrite(c.pwmChannelA, 0.f);
  }
  begun_ = true;
  safeState();
  return true;
}

void Tb6612Driver::drive(Side side, float percent, bool brake) {
  if (!begun_) return;
  const auto& c = ch(side);
  const int i = static_cast<int>(side);
  if (!enabled_) percent = 0;
  if (percent > 0) {
    hal_.digitalOut(c.a, true);
    hal_.digitalOut(c.b, false);
    hal_.pwmWrite(c.pwmChannelA, clampDuty(percent));
  } else if (percent < 0) {
    hal_.digitalOut(c.a, false);
    hal_.digitalOut(c.b, true);
    hal_.pwmWrite(c.pwmChannelA, clampDuty(percent));
  } else if (brake && enabled_) {
    hal_.digitalOut(c.a, true);
    hal_.digitalOut(c.b, true);
    hal_.pwmWrite(c.pwmChannelA, 1.f);
  } else {
    hal_.digitalOut(c.a, false);
    hal_.digitalOut(c.b, false);
    hal_.pwmWrite(c.pwmChannelA, 0.f);
  }
  last_[i] = percent;
}

void Tb6612Driver::setEnabled(bool en) {
  if (!begun_) return;
  if (!en) {
    safeState();
    return;
  }
  enabled_ = true;
  writeEnable(true);
}

void Tb6612Driver::safeState() {
  enabled_ = false;
  if (!begun_) return;
  for (Side s : {Side::LEFT, Side::RIGHT}) {
    const auto& c = ch(s);
    hal_.pwmWrite(c.pwmChannelA, 0.f);
    hal_.digitalOut(c.a, false);
    hal_.digitalOut(c.b, false);
    last_[static_cast<int>(s)] = 0;
  }
  writeEnable(false);
}

// ---------------------------------------------------------------- DRV8833
bool Drv8833Driver::begin() {
  if (pins_.enable != kNoPin) {
    hal_.pinOutput(pins_.enable);
    writeEnable(false);
  }
  for (Side s : {Side::LEFT, Side::RIGHT}) {
    const auto& c = ch(s);
    if (c.a == kNoPin || c.b == kNoPin) return false;
    if (!hal_.pwmSetup(c.pwmChannelA, pins_.pwmFrequencyHz, pins_.pwmResolutionBits, c.a)) return false;
    if (!hal_.pwmSetup(c.pwmChannelB, pins_.pwmFrequencyHz, pins_.pwmResolutionBits, c.b)) return false;
    hal_.pwmWrite(c.pwmChannelA, 0.f);
    hal_.pwmWrite(c.pwmChannelB, 0.f);
  }
  begun_ = true;
  safeState();
  return true;
}

void Drv8833Driver::drive(Side side, float percent, bool brake) {
  if (!begun_) return;
  const auto& c = ch(side);
  if (!enabled_) percent = 0;
  if (percent > 0) {
    hal_.pwmWrite(c.pwmChannelB, 0.f);
    hal_.pwmWrite(c.pwmChannelA, clampDuty(percent));
  } else if (percent < 0) {
    hal_.pwmWrite(c.pwmChannelA, 0.f);
    hal_.pwmWrite(c.pwmChannelB, clampDuty(percent));
  } else if (brake && enabled_) {
    hal_.pwmWrite(c.pwmChannelA, 1.f);
    hal_.pwmWrite(c.pwmChannelB, 1.f);
  } else {
    hal_.pwmWrite(c.pwmChannelA, 0.f);
    hal_.pwmWrite(c.pwmChannelB, 0.f);
  }
  last_[static_cast<int>(side)] = percent;
}

void Drv8833Driver::setEnabled(bool en) {
  if (!begun_) return;
  if (!en) {
    safeState();
    return;
  }
  enabled_ = true;
  writeEnable(true);
}

void Drv8833Driver::safeState() {
  enabled_ = false;
  if (!begun_) return;
  for (Side s : {Side::LEFT, Side::RIGHT}) {
    const auto& c = ch(s);
    hal_.pwmWrite(c.pwmChannelA, 0.f);
    hal_.pwmWrite(c.pwmChannelB, 0.f);
    last_[static_cast<int>(s)] = 0;
  }
  writeEnable(false);
}

// ---------------------------------------------------------------- L298N
bool L298nDriver::begin() {
  for (Side s : {Side::LEFT, Side::RIGHT}) {
    const auto& c = ch(s);
    if (c.a == kNoPin || c.b == kNoPin || c.pwm == kNoPin) return false;
    if (!hal_.pwmSetup(c.pwmChannelA, pins_.pwmFrequencyHz, pins_.pwmResolutionBits, c.pwm)) return false;
    hal_.pwmWrite(c.pwmChannelA, 0.f);  // EN=L първо
    hal_.pinOutput(c.a);
    hal_.pinOutput(c.b);
    hal_.digitalOut(c.a, false);
    hal_.digitalOut(c.b, false);
  }
  begun_ = true;
  safeState();
  return true;
}

void L298nDriver::drive(Side side, float percent, bool brake) {
  if (!begun_) return;
  const auto& c = ch(side);
  if (!enabled_) percent = 0;
  if (percent > 0) {
    hal_.digitalOut(c.a, true);
    hal_.digitalOut(c.b, false);
    hal_.pwmWrite(c.pwmChannelA, clampDuty(percent));
  } else if (percent < 0) {
    hal_.digitalOut(c.a, false);
    hal_.digitalOut(c.b, true);
    hal_.pwmWrite(c.pwmChannelA, clampDuty(percent));
  } else if (brake && enabled_) {
    hal_.digitalOut(c.a, false);
    hal_.digitalOut(c.b, false);
    hal_.pwmWrite(c.pwmChannelA, 1.f);  // IN1=IN2 при EN=H -> спиране
  } else {
    hal_.pwmWrite(c.pwmChannelA, 0.f);  // EN=L -> свободно въртене
    hal_.digitalOut(c.a, false);
    hal_.digitalOut(c.b, false);
  }
  last_[static_cast<int>(side)] = percent;
}

void L298nDriver::setEnabled(bool en) {
  if (!begun_) return;
  if (!en) {
    safeState();
    return;
  }
  enabled_ = true;
}

void L298nDriver::safeState() {
  enabled_ = false;
  if (!begun_) return;
  for (Side s : {Side::LEFT, Side::RIGHT}) {
    const auto& c = ch(s);
    hal_.pwmWrite(c.pwmChannelA, 0.f);
    hal_.digitalOut(c.a, false);
    hal_.digitalOut(c.b, false);
    last_[static_cast<int>(s)] = 0;
  }
}

}  // namespace bds
