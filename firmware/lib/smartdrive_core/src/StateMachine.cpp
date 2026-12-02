#include "StateMachine.h"

namespace bds {

const char* stateName(State s) {
  switch (s) {
    case State::BOOTING: return "BOOTING";
    case State::DISARMED: return "DISARMED";
    case State::CONNECTED: return "CONNECTED";
    case State::ARMED: return "ARMED";
    case State::DRIVING: return "DRIVING";
    case State::STOPPED: return "STOPPED";
    case State::EMERGENCY_STOP: return "EMERGENCY_STOP";
    case State::FAULT: return "FAULT";
  }
  return "?";
}

bool isValidTransition(State from, State to) {
  switch (from) {
    case State::BOOTING:
      return to == State::DISARMED || to == State::FAULT;
    case State::DISARMED:
      return to == State::CONNECTED || to == State::EMERGENCY_STOP || to == State::FAULT;
    case State::CONNECTED:
      return to == State::DISARMED || to == State::ARMED || to == State::EMERGENCY_STOP || to == State::FAULT;
    case State::ARMED:
      return to == State::DRIVING || to == State::STOPPED || to == State::CONNECTED || to == State::DISARMED ||
             to == State::EMERGENCY_STOP || to == State::FAULT;
    case State::DRIVING:
      return to == State::ARMED || to == State::STOPPED || to == State::CONNECTED || to == State::DISARMED ||
             to == State::EMERGENCY_STOP || to == State::FAULT;
    case State::STOPPED:
      // От STOPPED към движение само през ARMED (изисква се неутрална команда 0/0).
      return to == State::ARMED || to == State::CONNECTED || to == State::DISARMED || to == State::EMERGENCY_STOP ||
             to == State::FAULT;
    case State::EMERGENCY_STOP:
      // Само CLEAR_FAULT -> CONNECTED/DISARMED. Нов FAULT е позволен (по-тежко състояние).
      return to == State::CONNECTED || to == State::DISARMED || to == State::FAULT;
    case State::FAULT:
      return to == State::CONNECTED || to == State::DISARMED;
  }
  return false;
}

}  // namespace bds
