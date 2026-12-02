// BDS SmartDrive 4WD — System State Manager + Command Watchdog.
#pragma once
#include <stdint.h>

#include "ProtocolDefs.h"

namespace bds {

using proto::State;

const char* stateName(State s);

// Таблица на валидните преходи (виж docs/13_SYSTEM_ARCHITECTURE_BG.md).
bool isValidTransition(State from, State to);

class StateMachine {
 public:
  State state() const { return state_; }
  // Връща false и НЕ променя състоянието, ако преходът е невалиден.
  bool transition(State to, uint32_t nowMs) {
    if (to == state_) return true;
    if (!isValidTransition(state_, to)) {
      rejected_++;
      return false;
    }
    prev_ = state_;
    state_ = to;
    sinceMs_ = nowMs;
    return true;
  }
  State previous() const { return prev_; }
  uint32_t enteredAtMs() const { return sinceMs_; }
  uint32_t rejectedTransitions() const { return rejected_; }
  bool isArmedFamily() const {
    return state_ == State::ARMED || state_ == State::DRIVING || state_ == State::STOPPED;
  }

 private:
  State state_ = State::BOOTING;
  State prev_ = State::BOOTING;
  uint32_t sinceMs_ = 0;
  uint32_t rejected_ = 0;
};

// Command watchdog: само валидни DRIVE команди го опресняват (HEARTBEAT — НЕ).
class CommandWatchdog {
 public:
  void configure(uint32_t timeoutMs) { timeoutMs_ = timeoutMs; }
  void feed(uint32_t nowMs) { lastMs_ = nowMs; active_ = true; }
  void stop() { active_ = false; }
  bool active() const { return active_; }
  bool expired(uint32_t nowMs) const { return active_ && (nowMs - lastMs_) > timeoutMs_; }
  uint32_t timeoutMs() const { return timeoutMs_; }
  uint32_t ageMs(uint32_t nowMs) const { return nowMs - lastMs_; }

 private:
  uint32_t timeoutMs_ = 350;
  uint32_t lastMs_ = 0;
  bool active_ = false;
};

}  // namespace bds
