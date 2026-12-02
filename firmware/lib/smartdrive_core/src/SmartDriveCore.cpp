#include "SmartDriveCore.h"

#include <stdio.h>

namespace bds {

using proto::Param;
using proto::State;
namespace Special = proto::Special;

SmartDriveCore::SmartDriveCore(IMotorDriver& driver, ISettingsStore& store, IFrameSink& sink, IHal* hal,
                               const CoreConfig& cfg, int8_t servoPin, uint8_t servoChannel, ILogger* logger)
    : driver_(driver),
      sink_(sink),
      logger_(logger),
      cfg_(cfg),
      features_(cfg.features),
      settings_(store),
      motors_(driver),
      us_(cfg.features.ultrasonic),
      cur_(cfg.features.current),
      servo_(hal, cfg.features.servo, servoPin, servoChannel),
      imu_(cfg.features.imu) {
  motors_.setHardLimit(cfg.bench.maxOutputPct);
}

void SmartDriveCore::log(const char* msg) {
  if (logger_) logger_->log(msg);
}

void SmartDriveCore::begin(uint32_t nowMs) {
  bootMs_ = nowMs;
  const bool loaded = settings_.load();
  applySettings();
  if (!loaded) {
    settings_.save();
    log("settings: defaults loaded");
  }

  // Хардуерната конфигурация се проверява ПРЕДИ да се пипне който и да е извод.
  if (!loaded) raiseDtc(proto::Dtc::B0402, nowMs, false);
  if (!cfg_.hwValidation.ok) {
    log("FAULT: invalid hardware configuration");
    raiseDtc(proto::Dtc::B0401, nowMs);
    enterFault(FaultCode::INVALID_HW_CONFIG, nowMs);
    return;
  }
  if (!driver_.begin()) {
    log("FAULT: motor driver unavailable");
    raiseDtc(proto::Dtc::P0A00, nowMs);
    enterFault(FaultCode::MOTOR_DRIVER_UNAVAILABLE, nowMs);
    return;
  }
  driver_.safeState();
  if (features_.servo) {
    servo_.begin(settings_.get());
    lastServoTarget_ = servo_.targetAngle();
  }
  sm_.transition(State::DISARMED, nowMs);
  event(SafetyEvent::BOOT);
  if (!loaded) event(SafetyEvent::CONFIG_DEFAULTS_LOADED);
  char buf[96];
  snprintf(buf, sizeof(buf), "boot ok: profile=%s state=%s", driver_.name(), stateName(sm_.state()));
  log(buf);
}

void SmartDriveCore::applySettings() {
  const Settings& s = settings_.get();
  motors_.configure(s);
  wd_.configure(static_cast<uint32_t>(s.watchdogMs()));
  cur_.configure(s);
  servo_.configure(s);
  imu_.configure(s);
}

// ---------------------------------------------------------------- BLE lifecycle
void SmartDriveCore::onClientConnected(uint32_t nowMs) {
  connected_ = true;
  handshake_ = false;
  haveDriveSeq_ = false;
  lastRxMs_ = nowMs;
  linkTimedOut_ = false;
  if (sm_.state() == State::DISARMED) sm_.transition(State::CONNECTED, nowMs);
  event(SafetyEvent::CLIENT_CONNECTED);
  log("client connected");
}

void SmartDriveCore::onClientDisconnected(uint32_t nowMs) {
  connected_ = false;
  handshake_ = false;
  haveDriveSeq_ = false;
  if (servo_.scanning()) servo_.stopScan();
  if (sm_.isArmedFamily()) {
    raiseDtc(proto::Dtc::U0100, nowMs, false);
    disarm(State::DISARMED, SafetyEvent::DISCONNECT_STOP, nowMs);
  } else if (sm_.state() == State::CONNECTED) {
    sm_.transition(State::DISARMED, nowMs);
  }
  // EMERGENCY_STOP и FAULT остават (latched).
  log("client disconnected -> motors off");
}

// ---------------------------------------------------------------- frames
void SmartDriveCore::onFrame(Channel ch, const uint8_t* data, size_t len, uint32_t nowMs) {
  Command c;
  const ErrorCode e = decodeCommand(data, len, c);
  if (e != ErrorCode::OK) {
    diag_.rxRejected++;
    diag_.lastError = e;
    uint8_t t = 0;
    uint16_t s = 0;
    peekHeader(data, len, t, s);
    FrameWriter w(MsgType::ERROR, nextSeq());
    w.u8(t).u16(s).u8(static_cast<uint8_t>(e));
    if (w.finish()) sink_.send(Channel::EVENTS, w.data(), w.size());
    return;
  }
  // Само валидни кадри поддържат връзката жива.
  lastRxMs_ = nowMs;
  linkTimedOut_ = false;

  const auto t = static_cast<MsgType>(c.type);
  bool channelOk;
  if (ch == Channel::DRIVE) {
    channelOk = t == MsgType::DRIVE || t == MsgType::STOP || t == MsgType::EMERGENCY_STOP || t == MsgType::HEARTBEAT;
  } else if (ch == Channel::SYSTEM) {
    channelOk = t != MsgType::DRIVE;
  } else {
    channelOk = false;
  }
  // EMERGENCY_STOP се изпълнява ВИНАГИ, независимо от канала.
  if (!channelOk && t != MsgType::EMERGENCY_STOP) {
    reject(c, ErrorCode::WRONG_CHANNEL, nowMs);
    return;
  }
  diag_.rxOk++;
  handle(ch, c, nowMs);
}

void SmartDriveCore::reject(const Command& c, ErrorCode e, uint32_t nowMs) {
  diag_.rxRejected++;
  diag_.lastError = e;
  if (c.type == static_cast<uint8_t>(MsgType::DRIVE)) {
    // DRIVE идва на 20 Hz — ограничаваме ERROR отговорите, за да не задръстим връзката.
    if (nowMs - lastDriveErrorMs_ < 250 && lastDriveErrorMs_ != 0) return;
    lastDriveErrorMs_ = nowMs == 0 ? 1 : nowMs;
  }
  FrameWriter w(MsgType::ERROR, nextSeq());
  w.u8(c.type).u16(c.seq).u8(static_cast<uint8_t>(e));
  if (w.finish()) sink_.send(Channel::EVENTS, w.data(), w.size());
}

void SmartDriveCore::ack(const Command& c) {
  FrameWriter w(MsgType::ACK, nextSeq());
  w.u8(c.type).u16(c.seq).u8(0);
  if (w.finish()) sink_.send(Channel::EVENTS, w.data(), w.size());
}

void SmartDriveCore::event(SafetyEvent ev) {
  FrameWriter w(MsgType::SAFETY_EVENT, nextSeq());
  w.u8(static_cast<uint8_t>(ev)).u8(static_cast<uint8_t>(sm_.state())).u8(static_cast<uint8_t>(fault_));
  if (connected_ && w.finish()) sink_.send(Channel::EVENTS, w.data(), w.size());
}

void SmartDriveCore::handle(Channel, const Command& c, uint32_t nowMs) {
  const State st = sm_.state();
  switch (static_cast<MsgType>(c.type)) {
    case MsgType::EMERGENCY_STOP:
      emergencyStop(nowMs);
      ack(c);
      return;
    case MsgType::HEARTBEAT:
      return;  // само поддържа връзката; НЕ опреснява command watchdog
    case MsgType::HELLO:
      handshake_ = true;
      haveDriveSeq_ = false;
      if (sm_.isArmedFamily()) disarm(State::CONNECTED, SafetyEvent::DISARMED, nowMs);
      sendDeviceInfo();
      ack(c);
      sendTelemetryNow(nowMs);
      return;
    case MsgType::GET_STATUS:
      sendTelemetryNow(nowMs);
      sendDiagnostics();
      ack(c);
      return;
    case MsgType::STOP:
      // STOP е безопасна команда и се приема винаги.
      if (sm_.isArmedFamily()) {
        cmdLeft_ = cmdRight_ = 0;
        motors_.stopSmooth();
        sm_.transition(State::STOPPED, nowMs);
        event(SafetyEvent::STOP_REQUESTED);
      }
      ack(c);
      return;
    case MsgType::DISARM:
      if (sm_.isArmedFamily()) disarm(State::CONNECTED, SafetyEvent::DISARMED, nowMs);
      ack(c);
      return;
    default:
      break;
  }

  if (!handshake_) {
    reject(c, ErrorCode::NO_HELLO, nowMs);
    return;
  }

  switch (static_cast<MsgType>(c.type)) {
    case MsgType::ARM:
      if (st == State::EMERGENCY_STOP) return reject(c, ErrorCode::ESTOP_LATCHED, nowMs);
      if (st == State::FAULT) return reject(c, ErrorCode::FAULT_ACTIVE, nowMs);
      if (sm_.isArmedFamily()) return ack(c);
      if (st != State::CONNECTED) return reject(c, ErrorCode::INVALID_STATE, nowMs);
      if (!driver_.available()) {
        enterFault(FaultCode::MOTOR_DRIVER_UNAVAILABLE, nowMs);
        return reject(c, ErrorCode::FAULT_ACTIVE, nowMs);
      }
      // Хардуерно заключени физически мотори: ARM е невъзможен (приложението не може да го заобиколи).
      if (driver_.isPhysical() && cfg_.motorsLocked) return reject(c, ErrorCode::HARDWARE_LOCKED, nowMs);
      // Не въоръжаваме обърната или силно наклонена количка.
      if (features_.imu && settings_.get().imuProtection() && imu_.healthy(nowMs) && (imu_.tiltStop() || imu_.rollover())) {
        return reject(c, ErrorCode::INVALID_STATE, nowMs);
      }
      if (!settings_.validateAll(settings_.get())) {
        enterFault(FaultCode::INVALID_SETTINGS, nowMs);
        return reject(c, ErrorCode::FAULT_ACTIVE, nowMs);
      }
      applySettings();
      cmdLeft_ = cmdRight_ = 0;
      haveDriveSeq_ = false;
      motors_.enable();
      wd_.feed(nowMs);
      sm_.transition(State::ARMED, nowMs);
      event(SafetyEvent::ARMED);
      ack(c);
      log("ARMED");
      return;

    case MsgType::CLEAR_FAULT:
      if (st != State::EMERGENCY_STOP && st != State::FAULT) return reject(c, ErrorCode::INVALID_STATE, nowMs);
      if (faultCauseActive()) return reject(c, ErrorCode::FAULT_ACTIVE, nowMs);
      fault_ = FaultCode::NONE;
      sm_.transition(connected_ ? State::CONNECTED : State::DISARMED, nowMs);
      event(SafetyEvent::FAULT_CLEARED);
      ack(c);
      return;

    case MsgType::GET_CONFIGURATION:
      if (c.u8a == Special::PARAM_ALL) {
        for (const auto& p : proto::kParams) sendConfigValue(p.id);
      } else if (findParam(c.u8a)) {
        sendConfigValue(c.u8a);
      } else {
        return reject(c, ErrorCode::UNKNOWN_PARAM, nowMs);
      }
      ack(c);
      return;

    case MsgType::SET_CONFIGURATION:
      handleSetConfig(c, nowMs);
      return;

    case MsgType::SET_SERVO_ANGLE:
      if (!features_.servo) return reject(c, ErrorCode::UNAVAILABLE, nowMs);
      if (st == State::EMERGENCY_STOP) return reject(c, ErrorCode::ESTOP_LATCHED, nowMs);
      if (st == State::DRIVING) return reject(c, ErrorCode::INVALID_STATE, nowMs);
      if (servo_.scanning()) return reject(c, ErrorCode::SCAN_ACTIVE, nowMs);
      if (!servo_.setAngle(c.u8a)) return reject(c, ErrorCode::OUT_OF_RANGE, nowMs);
      ack(c);
      return;

    case MsgType::SENSOR_SCAN: {
      if (!features_.servo || !features_.ultrasonic || !features_.ultrasonicOnServo) return reject(c, ErrorCode::UNAVAILABLE, nowMs);
      const auto action = static_cast<proto::ScanAction>(c.u8a);
      if (action == proto::ScanAction::START) {
        if (st == State::EMERGENCY_STOP) return reject(c, ErrorCode::ESTOP_LATCHED, nowMs);
        if (st == State::FAULT) return reject(c, ErrorCode::FAULT_ACTIVE, nowMs);
        // Радарното сканиране е разрешено само когато количката е спряла.
        if (st == State::DRIVING || !motors_.isIdle() || cmdLeft_ != 0 || cmdRight_ != 0) {
          return reject(c, ErrorCode::INVALID_STATE, nowMs);
        }
        servo_.startScan(nowMs);
        event(SafetyEvent::SCAN_STARTED);
      } else {
        servo_.stopScan();
      }
      ack(c);
      return;
    }

    case MsgType::DRIVE:
      handleDrive(c, nowMs);
      return;

    case MsgType::GET_DTC:
      sendDtcs();
      ack(c);
      return;

    case MsgType::CLEAR_DTC:
      if (sm_.isArmedFamily()) return reject(c, ErrorCode::REQUIRES_DISARMED, nowMs);
      dtc_.clearAll();
      event(SafetyEvent::DTC_CLEARED);
      ack(c);
      return;

    case MsgType::ACTUATOR_TEST:
      handleActuatorTest(c, nowMs);
      return;

    default:
      reject(c, ErrorCode::UNKNOWN_TYPE, nowMs);
      return;
  }
}

void SmartDriveCore::handleDrive(const Command& c, uint32_t nowMs) {
  diag_.driveCommands++;
  const State st = sm_.state();
  if (st == State::EMERGENCY_STOP) return reject(c, ErrorCode::ESTOP_LATCHED, nowMs);
  if (st == State::FAULT) return reject(c, ErrorCode::FAULT_ACTIVE, nowMs);
  if (!sm_.isArmedFamily()) return reject(c, ErrorCode::NOT_ARMED, nowMs);
  if (haveDriveSeq_ && !seqIsNewer(lastDriveSeq_, c.seq)) return reject(c, ErrorCode::STALE_SEQUENCE, nowMs);
  haveDriveSeq_ = true;
  lastDriveSeq_ = c.seq;
  wd_.feed(nowMs);

  if (st == State::STOPPED) {
    if (c.left == 0 && c.right == 0) {
      if (benchCooldown(nowMs)) return;  // тестов режим: пауза след прекъснат импулс
      sm_.transition(State::ARMED, nowMs);
      cmdLeft_ = cmdRight_ = 0;
      return;
    }
    return reject(c, ErrorCode::NEUTRAL_REQUIRED, nowMs);
  }
  if (servo_.scanning() && (c.left != 0 || c.right != 0)) {
    servo_.stopScan();  // движение прекратява сканирането; защитата блокира напред, докато сензорът не е напред
  }
  cmdLeft_ = c.left;
  cmdRight_ = c.right;
  brakeOnZero_ = (c.flags & proto::DriveFlag::BRAKE_ON_ZERO) != 0;
}

void SmartDriveCore::handleSetConfig(const Command& c, uint32_t nowMs) {
  if (sm_.isArmedFamily()) return reject(c, ErrorCode::REQUIRES_DISARMED, nowMs);
  const uint8_t id = c.u8a;
  if (id == Special::ACTION_CALIBRATE_CURRENT_ZERO) {
    if (!features_.current) return reject(c, ErrorCode::UNAVAILABLE, nowMs);
    cur_.beginZeroCalibration(nowMs);
    currentCalPending_ = true;
    ack(c);
    return;
  }
  if (id == Special::ACTION_FACTORY_RESET) {
    settings_.loadDefaults();
    settings_.save();
    applySettings();
    event(SafetyEvent::CONFIG_DEFAULTS_LOADED);
    for (const auto& p : proto::kParams) sendConfigValue(p.id);
    ack(c);
    return;
  }
  if (id == Special::ACTION_CALIBRATE_IMU) {
    if (!features_.imu) return reject(c, ErrorCode::UNAVAILABLE, nowMs);
    if (imu_.status(nowMs) != proto::SensorStatus::OK) return reject(c, ErrorCode::INVALID_STATE, nowMs);
    imu_.beginCalibration(nowMs);
    imuCalPending_ = true;
    ack(c);
    return;
  }
  if (id == static_cast<uint8_t>(Param::OBSTACLE_PROTECTION) && c.i16 != 0 && !features_.ultrasonic) {
    return reject(c, ErrorCode::UNAVAILABLE, nowMs);
  }
  if (id == static_cast<uint8_t>(Param::CURRENT_PROTECTION) && c.i16 != 0 && !features_.current) {
    return reject(c, ErrorCode::UNAVAILABLE, nowMs);
  }
  const ErrorCode e = settings_.set(id, c.i16);
  if (e != ErrorCode::OK) return reject(c, e, nowMs);
  settings_.save();
  applySettings();
  sendConfigValue(id);
  event(SafetyEvent::CONFIG_CHANGED);
  ack(c);
}

// ---------------------------------------------------------------- safety
bool SmartDriveCore::faultCauseActive() const {
  switch (fault_) {
    case FaultCode::INVALID_HW_CONFIG: return !cfg_.hwValidation.ok;
    case FaultCode::MOTOR_DRIVER_UNAVAILABLE: return !driver_.available();
    case FaultCode::INVALID_SETTINGS: return !settings_.validateAll(settings_.get());
    default: return false;
  }
}

void SmartDriveCore::emergencyStop(uint32_t nowMs, proto::Dtc reason, SafetyEvent ev) {
  pulseUntilMs_ = 0;
  if (sm_.state() != State::EMERGENCY_STOP) raiseDtc(reason, nowMs, true);
  motors_.emergencyStop();
  wd_.stop();
  cmdLeft_ = cmdRight_ = 0;
  if (servo_.scanning()) servo_.stopScan();
  // Приложението праща E-STOP по два канала — броим само реалния преход.
  if (sm_.state() != State::EMERGENCY_STOP) diag_.estopCount++;
  if (sm_.state() != State::FAULT && sm_.state() != State::BOOTING) {
    sm_.transition(State::EMERGENCY_STOP, nowMs);
  }
  event(ev);
  log("EMERGENCY STOP (latched)");
}

void SmartDriveCore::enterFault(FaultCode f, uint32_t nowMs) {
  motors_.emergencyStop();
  wd_.stop();
  cmdLeft_ = cmdRight_ = 0;
  fault_ = f;
  diag_.lastFault = f;
  sm_.transition(State::FAULT, nowMs);
  event(SafetyEvent::FAULT);
}

void SmartDriveCore::reportMotorDriverFault(uint32_t nowMs) {
  if (sm_.state() == State::FAULT) return;
  log("FAULT: motor driver fault");
  raiseDtc(proto::Dtc::P0A01, nowMs);
  enterFault(FaultCode::MOTOR_DRIVER_FAULT, nowMs);
}

void SmartDriveCore::disarm(State to, SafetyEvent ev, uint32_t nowMs) {
  motors_.cutOutputs();
  wd_.stop();
  cmdLeft_ = cmdRight_ = 0;
  sm_.transition(to, nowMs);
  event(ev);
}

SmartDriveCore::Gate SmartDriveCore::obstacleGate(int left, int right, uint32_t nowMs) const {
  Gate g{left, right, false, false};
  if (!(settings_.get().obstacleProtection() && features_.ultrasonic)) return g;
  if (left + right <= 0) return g;  // назад или въртене на място — разрешено
  const bool fresh = us_.status(nowMs) == proto::SensorStatus::OK && sensorForwardFacing();
  const float d = us_.distanceCm();
  const int slow = settings_.get().obstacleWarnSpeed();
  if (!fresh || d < static_cast<float>(settings_.get().obstacleStopCm())) {
    // Консервативно: без актуално измерване напред -> движението напред се блокира.
    if (g.left > 0) g.left = 0;
    if (g.right > 0) g.right = 0;
    g.blocking = true;
  } else if (d < static_cast<float>(settings_.get().obstacleWarnCm())) {
    if (g.left > slow) g.left = slow;
    if (g.right > slow) g.right = slow;
    g.warning = true;
  }
  return g;
}

void SmartDriveCore::updateMotionState(uint32_t nowMs) {
  const State st = sm_.state();
  const bool moving = !motors_.isIdle();
  if (st == State::ARMED && moving) sm_.transition(State::DRIVING, nowMs);
  else if (st == State::DRIVING && !moving) sm_.transition(State::ARMED, nowMs);
}

// ---------------------------------------------------------------- tick
void SmartDriveCore::tick(uint32_t nowMs) {
  // 1) Калибрация на ACS712
  if (currentCalPending_) {
    int16_t z;
    if (cur_.pollZeroCalibration(nowMs, z)) {
      currentCalPending_ = false;
      settings_.set(static_cast<uint8_t>(Param::CURRENT_ZERO_MV), z);
      settings_.save();
      applySettings();
      sendConfigValue(static_cast<uint8_t>(Param::CURRENT_ZERO_MV));
      event(SafetyEvent::CONFIG_CHANGED);
    } else if (!cur_.calibrating()) {
      currentCalPending_ = false;
    }
  }

  // 2) Link timeout: няма никакви валидни кадри
  if (connected_ && !linkTimedOut_ && (nowMs - lastRxMs_) > proto::Timing::LinkTimeoutMs) {
    linkTimedOut_ = true;
    diag_.linkTimeouts++;
    raiseDtc(proto::Dtc::U0102, nowMs, false);
    if (sm_.isArmedFamily()) disarm(State::CONNECTED, SafetyEvent::LINK_TIMEOUT, nowMs);
    else event(SafetyEvent::LINK_TIMEOUT);
  }

  // 3) Command watchdog: няма валидна DRIVE команда в рамките на таймаута
  if (sm_.isArmedFamily() && wd_.expired(nowMs)) {
    diag_.watchdogTrips++;
    raiseDtc(proto::Dtc::U0101, nowMs, false);
    disarm(State::CONNECTED, SafetyEvent::WATCHDOG_TIMEOUT, nowMs);
    log("WATCHDOG timeout -> motors off, re-ARM required");
  }

  // 4) Цели на моторите (с защита от препятствия, преизчислявана всеки цикъл)
  if (sm_.isArmedFamily()) {
    if (sm_.state() == State::STOPPED) {
      motors_.setTargets(0, 0, brakeOnZero_);
      obstacleBlocking_ = obstacleWarning_ = false;
    } else {
      const Gate g = obstacleGate(cmdLeft_, cmdRight_, nowMs);
      if (g.blocking != obstacleBlocking_) {
        event(g.blocking ? SafetyEvent::OBSTACLE_BLOCK : SafetyEvent::OBSTACLE_CLEAR);
        if (g.blocking) raiseDtc(proto::Dtc::C0201, nowMs, true);
        else dtc_.setActive(proto::Dtc::C0201, false);
      }
      obstacleBlocking_ = g.blocking;
      obstacleWarning_ = g.warning;
      motors_.setTargets(g.left, g.right, brakeOnZero_);
    }
    // Actuator test: кратък импулс (само при отключени тестове и физически отключени мотори).
    if (pulseUntilMs_ != 0) {
      if (static_cast<int32_t>(pulseUntilMs_ - nowMs) > 0 && sm_.state() != State::STOPPED) motors_.setTargets(pulseL_, pulseR_, false);
      else {
        pulseUntilMs_ = 0;
        pulseL_ = pulseR_ = 0;
      }
    }
    // 4b) Тестов режим: всяко непрекъснато движение е ограничено до maxPulseMs, след което
    //     моторите спират (STOPPED) и се изисква неутрална команда 0/0 + пауза преди нов импулс.
    if (cfg_.bench.maxPulseMs != 0) {
      const bool moving = sm_.state() != State::STOPPED &&
                          (motors_.target(Side::LEFT) != 0.f || motors_.target(Side::RIGHT) != 0.f);
      if (!moving) {
        benchMoving_ = false;
      } else if (!benchMoving_) {
        benchMoving_ = true;
        benchStartMs_ = nowMs;
      } else if (nowMs - benchStartMs_ >= cfg_.bench.maxPulseMs) {
        benchMoving_ = false;
        benchCutCount_++;
        benchHoldUntilMs_ = nowMs + cfg_.bench.cooldownMs;
        if (benchHoldUntilMs_ == 0) benchHoldUntilMs_ = 1;
        cmdLeft_ = cmdRight_ = 0;
        pulseUntilMs_ = 0;
        pulseL_ = pulseR_ = 0;
        motors_.stopSmooth();
        sm_.transition(State::STOPPED, nowMs);
        event(SafetyEvent::STOP_REQUESTED);
        log("BENCH: pulse limit reached -> STOPPED (release the control to 0/0)");
      }
    }
  } else {
    obstacleBlocking_ = obstacleWarning_ = false;
    benchMoving_ = false;
  }

  // 5) Серво / радар
  if (features_.servo) {
    const bool fresh = us_.hasFresh(nowMs) && us_.lastValidMs() >= servo_.settleStartedMs() + ServoController::kSettleMs / 2;
    const bool takePoint = servo_.update(nowMs, fresh);
    if (features_.ultrasonicOnServo && servo_.targetAngle() != lastServoTarget_) {
      lastServoTarget_ = servo_.targetAngle();
      us_.reset();  // старите проби са за друга посока
    }
    if (takePoint) sendRadarPoint(nowMs);
    if (servo_.scanJustFinished()) event(SafetyEvent::SCAN_FINISHED);
  }

  // 5b) IMU и ток
  if (imuCalPending_) {
    int16_t b[6];
    bool ok = false;
    if (imu_.pollCalibration(nowMs, b, ok)) {
      imuCalPending_ = false;
      if (ok) {
        const Param ids[6] = {Param::IMU_GYRO_BIAS_X, Param::IMU_GYRO_BIAS_Y, Param::IMU_GYRO_BIAS_Z,
                              Param::IMU_ACCEL_OFF_X, Param::IMU_ACCEL_OFF_Y, Param::IMU_ACCEL_OFF_Z};
        for (int i = 0; i < 6; ++i) settings_.set(static_cast<uint8_t>(ids[i]), b[i]);
        settings_.set(static_cast<uint8_t>(Param::IMU_CALIBRATED), 1);
        settings_.save();
        applySettings();
        for (int i = 33; i <= 39; ++i) sendConfigValue(static_cast<uint8_t>(i));
        event(SafetyEvent::CONFIG_CHANGED);
        log("IMU calibrated");
      } else {
        log("IMU calibration rejected: vehicle moved");
        FrameWriter w(MsgType::ERROR, nextSeq());
        w.u8(static_cast<uint8_t>(MsgType::SET_CONFIGURATION)).u16(0).u8(static_cast<uint8_t>(ErrorCode::INVALID_STATE));
        if (w.finish()) sink_.send(Channel::EVENTS, w.data(), w.size());
      }
    }
  }
  updateImuSafety(nowMs);
  updateCurrentSafety(nowMs);
  if (features_.ultrasonic) {
    const bool usFail = us_.status(nowMs) == proto::SensorStatus::TIMEOUT;
    if (usFail && !usFailSeen_) raiseDtc(proto::Dtc::C0200, nowMs, true);
    if (!usFail && usFailSeen_) dtc_.setActive(proto::Dtc::C0200, false);
    usFailSeen_ = usFail;
  }

  // 6) Мотори
  motors_.update(nowMs);
  updateMotionState(nowMs);

  // 7) Телеметрия
  if (connected_) {
    if (nowMs - lastStateTxMs_ >= proto::Timing::TelemetryIntervalMs) sendState(nowMs);
    if (nowMs - lastSensorTxMs_ >= proto::Timing::SensorTelemetryIntervalMs) sendSensors(nowMs);
    if (nowMs - lastDiagTxMs_ >= proto::Timing::DiagnosticsIntervalMs) {
      lastDiagTxMs_ = nowMs;
      sendDiagnostics();
    }
    if (features_.imu && nowMs - lastImuTxMs_ >= proto::Timing::ImuTelemetryIntervalMs) sendImu(nowMs);
    if (nowMs - lastPowerTxMs_ >= proto::Timing::PowerTelemetryIntervalMs) sendPower(nowMs);
  }
}

// ---------------------------------------------------------------- telemetry
uint8_t SmartDriveCore::capabilities() const {
  uint8_t c = 0;
  if (driver_.isPhysical()) c |= proto::Cap::PHYSICAL_MOTORS;
  if (features_.ultrasonic) c |= proto::Cap::ULTRASONIC;
  if (features_.servo) c |= proto::Cap::SERVO;
  if (features_.current) c |= proto::Cap::CURRENT_SENSOR;
  if (features_.voltage) c |= proto::Cap::VOLTAGE_SENSOR;
  if (driver_.supportsBrake()) c |= proto::Cap::BRAKE_MODE;
  if (cfg_.profile == proto::HwProfile::SIMULATION) c |= proto::Cap::SIMULATED_DATA;
  if (features_.imu) c |= proto::Cap::IMU;
  return c;
}

uint8_t SmartDriveCore::stateFlags(uint32_t) const {
  uint8_t f = 0;
  if (handshake_) f |= proto::StateFlag::HANDSHAKE_OK;
  if (settings_.get().obstacleProtection() && features_.ultrasonic) f |= proto::StateFlag::OBSTACLE_PROTECTION;
  if (obstacleBlocking_) f |= proto::StateFlag::OBSTACLE_BLOCKING;
  if (obstacleWarning_) f |= proto::StateFlag::OBSTACLE_WARNING;
  if (driver_.isPhysical()) f |= proto::StateFlag::PHYSICAL_MOTORS;
  if (servo_.scanning()) f |= proto::StateFlag::SCAN_ACTIVE;
  if (motors_.directionChangePending()) f |= proto::StateFlag::DIRECTION_CHANGE;
  if (cfg_.profile == proto::HwProfile::SIMULATION) f |= proto::StateFlag::SIMULATED;
  return f;
}

static int8_t roundPct(float v) {
  int r = static_cast<int>(v >= 0 ? v + 0.5f : v - 0.5f);
  if (r > 100) r = 100;
  if (r < -100) r = -100;
  return static_cast<int8_t>(r);
}

void SmartDriveCore::sendState(uint32_t nowMs) {
  lastStateTxMs_ = nowMs;
  FrameWriter w(MsgType::TELEMETRY_STATE, nextSeq());
  w.u8(static_cast<uint8_t>(sm_.state()))
      .u8(static_cast<uint8_t>(fault_))
      .i8(cmdLeft_)
      .i8(cmdRight_)
      .i8(roundPct(motors_.output(Side::LEFT)))
      .i8(roundPct(motors_.output(Side::RIGHT)))
      .u8(static_cast<uint8_t>(settings_.get().maxSpeed()))
      .u8(stateFlags(nowMs))
      .u32((nowMs - bootMs_) / 1000);
  if (w.finish()) {
    sink_.send(Channel::TELEMETRY, w.data(), w.size());
    diag_.telemetrySent++;
  }
}

void SmartDriveCore::sendSensors(uint32_t nowMs) {
  lastSensorTxMs_ = nowMs;
  uint16_t dist = Special::DISTANCE_NA;
  auto dstatus = us_.status(nowMs);
  if (us_.enabled() && us_.distanceCm() > 0 && dstatus == proto::SensorStatus::OK) {
    dist = static_cast<uint16_t>(us_.distanceCm() * 10.f + 0.5f);
    if (!sensorForwardFacing()) dstatus = proto::SensorStatus::NOT_FORWARD;
  }
  const uint32_t age = us_.ageMs(nowMs);
  FrameWriter w(MsgType::TELEMETRY_SENSORS, nextSeq());
  w.u16(dist)
      .u8(static_cast<uint8_t>(dstatus))
      .u8(features_.servo ? static_cast<uint8_t>(servo_.angle()) : 255)
      .i16(cur_.currentMa(nowMs))
      .u8(static_cast<uint8_t>(cur_.status(nowMs)))
      .u16(Special::VOLTAGE_NA)  // няма схема за измерване на напрежение
      .i16(cur_.status(nowMs) == proto::SensorStatus::OK ? cur_.peakMa()
                                                         : static_cast<int16_t>(Special::CURRENT_NA))
      .u16(age > 65535 ? 65535 : static_cast<uint16_t>(age));
  if (w.finish()) sink_.send(Channel::TELEMETRY, w.data(), w.size());
}

void SmartDriveCore::sendDiagnostics() {
  auto c16 = [](uint32_t v) { return static_cast<uint16_t>(v > 65535 ? 65535 : v); };
  FrameWriter w(MsgType::DIAGNOSTICS, nextSeq());
  w.u16(c16(diag_.rxOk))
      .u16(c16(diag_.rxRejected))
      .u16(c16(diag_.watchdogTrips))
      .u16(c16(diag_.estopCount))
      .u8(static_cast<uint8_t>(diag_.linkTimeouts > 255 ? 255 : diag_.linkTimeouts))
      .u8(static_cast<uint8_t>(diag_.lastError))
      .u8(static_cast<uint8_t>(diag_.lastFault));
  if (w.finish()) sink_.send(Channel::TELEMETRY, w.data(), w.size());
}

void SmartDriveCore::sendRadarPoint(uint32_t nowMs) {
  const auto st = us_.status(nowMs);
  const uint16_t d = (st == proto::SensorStatus::OK && us_.distanceCm() > 0)
                         ? static_cast<uint16_t>(us_.distanceCm() * 10.f + 0.5f)
                         : Special::DISTANCE_NA;
  FrameWriter w(MsgType::RADAR_POINT, nextSeq());
  w.u8(static_cast<uint8_t>(servo_.angle())).u16(d).u8(static_cast<uint8_t>(st));
  if (w.finish()) sink_.send(Channel::TELEMETRY, w.data(), w.size());
}

void SmartDriveCore::sendTelemetryNow(uint32_t nowMs) {
  sendState(nowMs);
  sendSensors(nowMs);
}

void SmartDriveCore::sendDeviceInfo() {
  FrameWriter w(MsgType::DEVICE_INFO, nextSeq());
  w.u8(proto::kProtocolVersion)
      .u8(proto::kFwMajor)
      .u8(proto::kFwMinor)
      .u8(proto::kFwPatch)
      .u8(static_cast<uint8_t>(cfg_.profile))
      .u8(capabilities())
      .u32(cfg_.deviceId);
  if (w.finish()) sink_.send(Channel::DEVICE_INFO, w.data(), w.size());
}

void SmartDriveCore::sendConfigValue(uint8_t id) {
  FrameWriter w(MsgType::CONFIG_VALUE, nextSeq());
  w.u8(id).i16(settings_.value(id)).u8(proto::ConfigFlag::REQUIRES_DISARMED);
  if (w.finish()) sink_.send(Channel::CONFIGURATION, w.data(), w.size());
}

// ---------------------------------------------------------------- v1.1: DTC, IMU, ток, actuator tests
FreezeFrame SmartDriveCore::snapshot(uint32_t nowMs) const {
  FreezeFrame f;
  f.uptimeS = (nowMs - bootMs_) / 1000;
  f.state = static_cast<uint8_t>(sm_.state());
  f.leftOut = roundPct(motors_.output(Side::LEFT));
  f.rightOut = roundPct(motors_.output(Side::RIGHT));
  if (us_.status(nowMs) == proto::SensorStatus::OK && us_.distanceCm() > 0) f.distanceCm = static_cast<uint16_t>(us_.distanceCm() + 0.5f);
  f.currentMa = cur_.currentMa(nowMs);
  if (imu_.healthy(nowMs)) {
    auto c8 = [](float v) { return static_cast<int8_t>(v > 126 ? 126 : (v < -126 ? -126 : v)); };
    f.rollDeg = c8(imu_.rollDeg());
    f.pitchDeg = c8(imu_.pitchDeg());
  }
  return f;
}

void SmartDriveCore::raiseDtc(proto::Dtc d, uint32_t nowMs, bool active) {
  const bool isNew = dtc_.set(d, (nowMs - bootMs_) / 1000, snapshot(nowMs), active);
  if (isNew) {
    char buf[48];
    snprintf(buf, sizeof(buf), "DTC set: %u", static_cast<unsigned>(d));
    log(buf);
    event(SafetyEvent::DTC_SET);
  }
  if (connected_) sendDtc(static_cast<uint8_t>(d));
}

void SmartDriveCore::sendDtc(uint8_t id) {
  const DtcEntry& e = dtc_.entry(id);
  if (!e.latched) return;
  uint8_t st = 0;
  if (e.active) st |= proto::DtcStatus::ACTIVE;
  if (e.latched) st |= proto::DtcStatus::LATCHED;
  if (e.hasFreeze) st |= proto::DtcStatus::HAS_FREEZE_FRAME;
  FrameWriter w(MsgType::DTC_ENTRY, nextSeq());
  w.u8(id).u8(st).u8(e.count).u32(e.firstS).u32(e.lastS);
  if (w.finish()) sink_.send(Channel::EVENTS, w.data(), w.size());
  if (e.hasFreeze) {
    const FreezeFrame& f = e.freeze;
    FrameWriter z(MsgType::FREEZE_FRAME, nextSeq());
    z.u8(id).u32(f.uptimeS).u8(f.state).i8(f.leftOut).i8(f.rightOut).u16(f.distanceCm).i16(f.currentMa).i8(f.rollDeg).i8(f.pitchDeg);
    if (z.finish()) sink_.send(Channel::EVENTS, z.data(), z.size());
  }
}

void SmartDriveCore::sendDtcs() {
  for (uint8_t i = 1; i < DtcManager::kSlots; ++i) sendDtc(i);
}

void SmartDriveCore::updateImuSafety(uint32_t nowMs) {
  if (!features_.imu) return;
  const auto st = imu_.status(nowMs);
  const bool prot = settings_.get().imuProtection();
  const bool lost = st == proto::SensorStatus::SENSOR_FAULT || st == proto::SensorStatus::STALE;
  if (lost && !imuLost_) {
    imuLost_ = true;
    raiseDtc(proto::Dtc::C0300, nowMs, true);
    // Fail-safe: без IMU защитата от наклон не работи -> спираме движението.
    if (prot && sm_.isArmedFamily()) disarm(State::CONNECTED, SafetyEvent::IMU_LOST, nowMs);
    else event(SafetyEvent::IMU_LOST);
  } else if (!lost && imuLost_ && st == proto::SensorStatus::OK) {
    imuLost_ = false;
    dtc_.setActive(proto::Dtc::C0300, false);
  }
  if (st != proto::SensorStatus::OK) return;

  const bool tw = imu_.tiltWarning();
  if (tw && !tiltWarnSeen_) event(SafetyEvent::TILT_WARNING);
  tiltWarnSeen_ = tw;

  const bool ro = imu_.rollover();
  if (ro && !rolloverSeen_) {
    raiseDtc(proto::Dtc::C0302, nowMs, true);
    if (prot && sm_.isArmedFamily()) emergencyStop(nowMs, proto::Dtc::C0302, SafetyEvent::ROLLOVER);
    else event(SafetyEvent::ROLLOVER);
  } else if (!ro && rolloverSeen_) {
    dtc_.setActive(proto::Dtc::C0302, false);
  }
  rolloverSeen_ = ro;

  const bool ts = imu_.tiltStop() && !ro;
  if (ts && !tiltStopSeen_) {
    raiseDtc(proto::Dtc::C0301, nowMs, true);
    if (prot && sm_.isArmedFamily()) emergencyStop(nowMs, proto::Dtc::C0301, SafetyEvent::TILT_STOP);
    else event(SafetyEvent::TILT_STOP);
  } else if (!ts && tiltStopSeen_) {
    dtc_.setActive(proto::Dtc::C0301, false);
  }
  tiltStopSeen_ = ts;

  if (imu_.takeImpact()) {
    raiseDtc(proto::Dtc::C0303, nowMs, false);
    if (prot && sm_.isArmedFamily() && !motors_.isIdle()) emergencyStop(nowMs, proto::Dtc::C0303, SafetyEvent::IMPACT);
    else event(SafetyEvent::IMPACT);
  }
  if (imu_.takeHarshBrake()) {
    raiseDtc(proto::Dtc::C0304, nowMs, false);
    event(SafetyEvent::HARSH_BRAKE);
  }
  if (imu_.takeHarshAccel()) {
    raiseDtc(proto::Dtc::C0305, nowMs, false);
    event(SafetyEvent::HARSH_ACCEL);
  }
}

void SmartDriveCore::updateCurrentSafety(uint32_t nowMs) {
  if (!features_.current) return;
  const auto st = cur_.status(nowMs);
  const bool fault = st == proto::SensorStatus::SENSOR_FAULT;
  if (fault && !curFaultSeen_) raiseDtc(proto::Dtc::C0202, nowMs, true);
  if (!fault && curFaultSeen_) dtc_.setActive(proto::Dtc::C0202, false);
  curFaultSeen_ = fault;
  if (st != proto::SensorStatus::OK) {
    overSinceMs_ = 0;
    return;
  }
  int ma = cur_.currentMa(nowMs);
  if (ma < 0) ma = -ma;
  const Settings& s = settings_.get();

  const bool warn = ma >= s.currentWarnMa();
  if (warn && !overWarn_) {
    raiseDtc(proto::Dtc::P0A03, nowMs, true);
    event(SafetyEvent::OVERCURRENT_WARNING);
  } else if (!warn && overWarn_) {
    dtc_.setActive(proto::Dtc::P0A03, false);
  }
  overWarn_ = warn;

  // Защита: ток над лимита > 200 ms -> FAULT (не е единствената защита — предпазителят остава задължителен).
  if (s.currentProtection() && ma >= s.currentLimitMa()) {
    if (overSinceMs_ == 0) overSinceMs_ = nowMs == 0 ? 1 : nowMs;
    else if (nowMs - overSinceMs_ >= 200 && sm_.state() != State::FAULT) {
      raiseDtc(proto::Dtc::P0A02, nowMs, true);
      event(SafetyEvent::OVERCURRENT_STOP);
      enterFault(FaultCode::OVERCURRENT, nowMs);
      overSinceMs_ = 0;
    }
  } else {
    overSinceMs_ = 0;
  }

  // Подозрение за блокирал мотор: висок ток при голям изход > 1 s (евристика, не измерване на оборотите).
  const float ol = motors_.output(Side::LEFT), orr = motors_.output(Side::RIGHT);
  const bool driving = (ol > 30 || ol < -30 || orr > 30 || orr < -30);
  if (warn && driving) {
    if (stallSinceMs_ == 0) stallSinceMs_ = nowMs == 0 ? 1 : nowMs;
    else if (!stall_ && nowMs - stallSinceMs_ >= 1000) {
      stall_ = true;
      raiseDtc(proto::Dtc::P0A04, nowMs, true);
    }
  } else {
    stallSinceMs_ = 0;
    if (stall_) dtc_.setActive(proto::Dtc::P0A04, false);
    stall_ = false;
  }
}

void SmartDriveCore::handleActuatorTest(const Command& c, uint32_t nowMs) {
  if (!features_.actuatorTestsUnlocked) return reject(c, ErrorCode::HARDWARE_LOCKED, nowMs);
  const auto t = static_cast<proto::ActuatorTest>(c.u8a);
  if (sm_.state() == State::EMERGENCY_STOP) return reject(c, ErrorCode::ESTOP_LATCHED, nowMs);
  if (sm_.state() == State::FAULT) return reject(c, ErrorCode::FAULT_ACTIVE, nowMs);
  if (t == proto::ActuatorTest::SERVO_CENTER || t == proto::ActuatorTest::SERVO_SWEEP) {
    if (!features_.servo) return reject(c, ErrorCode::UNAVAILABLE, nowMs);
    if (sm_.state() == State::DRIVING) return reject(c, ErrorCode::INVALID_STATE, nowMs);
    if (t == proto::ActuatorTest::SERVO_CENTER) servo_.center();
    else servo_.startScan(nowMs);
  } else {
    if (!driver_.isPhysical() || cfg_.motorsLocked) return reject(c, ErrorCode::HARDWARE_LOCKED, nowMs);
    if (sm_.state() != State::ARMED) return reject(c, ErrorCode::NOT_ARMED, nowMs);
    int v = c.left;
    if (v > 30) v = 30;
    if (v < -30) v = -30;
    pulseL_ = t == proto::ActuatorTest::LEFT_PULSE ? static_cast<int8_t>(v) : 0;
    pulseR_ = t == proto::ActuatorTest::RIGHT_PULSE ? static_cast<int8_t>(v) : 0;
    pulseUntilMs_ = nowMs + 500;
    if (pulseUntilMs_ == 0) pulseUntilMs_ = 1;
  }
  event(SafetyEvent::ACTUATOR_TEST);
  ack(c);
}

uint8_t SmartDriveCore::hwFlags(uint32_t nowMs) const {
  uint8_t f = 0;
  if (!driver_.isPhysical() || cfg_.motorsLocked) f |= proto::HwFlag::MOTORS_LOCKED;
  if (features_.actuatorTestsUnlocked) f |= proto::HwFlag::ACTUATOR_TESTS_UNLOCKED;
  if (features_.imu) f |= proto::HwFlag::IMU_INSTALLED;
  if (features_.ultrasonicOnServo) f |= proto::HwFlag::US_ON_SERVO;
  if (imu_.calibrated()) f |= proto::HwFlag::IMU_CALIBRATED;
  if (cur_.status(nowMs) == proto::SensorStatus::OK) f |= proto::HwFlag::CURRENT_CALIBRATED;
  if (cfg_.profile == proto::HwProfile::SAFE_NO_MOTORS) f |= proto::HwFlag::SAFE_PROFILE;
  if (cfg_.profile == proto::HwProfile::SIMULATION) f |= proto::HwFlag::SIMULATED;
  return f;
}

uint8_t SmartDriveCore::protectionFlags(uint32_t nowMs) const {
  const Settings& s = settings_.get();
  uint8_t f = 0;
  if (s.obstacleProtection() && features_.ultrasonic) f |= proto::ProtFlag::OBSTACLE_ACTIVE;
  if (s.imuProtection() && features_.imu && imu_.healthy(nowMs)) f |= proto::ProtFlag::IMU_PROTECTION_ACTIVE;
  if (s.currentProtection() && features_.current && cur_.status(nowMs) == proto::SensorStatus::OK) f |= proto::ProtFlag::CURRENT_PROTECTION_ACTIVE;
  if (features_.imu && imu_.healthy(nowMs) && imu_.tiltWarning()) f |= proto::ProtFlag::TILT_WARNING;
  if (overWarn_) f |= proto::ProtFlag::OVERCURRENT_WARNING;
  if (stall_) f |= proto::ProtFlag::STALL_SUSPECTED;
  return f;
}

proto::DriverStatus SmartDriveCore::driverStatus() const {
  using D = proto::DriverStatus;
  if (!driver_.isPhysical()) return D::VIRTUAL;
  if (!driver_.available()) return D::UNAVAILABLE;
  if (fault_ == FaultCode::MOTOR_DRIVER_FAULT) return D::FAULT;
  if (cfg_.motorsLocked) return D::LOCKED;
  return driver_.enabled() ? D::ENABLED : D::READY;
}

void SmartDriveCore::sendImu(uint32_t nowMs) {
  lastImuTxMs_ = nowMs;
  const auto st = imu_.status(nowMs);
  const bool ok = st == proto::SensorStatus::OK;
  const int16_t NA = static_cast<int16_t>(Special::IMU_NA);
  auto c16 = [&](float v) -> int16_t {
    if (!ok) return NA;
    if (v > 32000) v = 32000;
    if (v < -32000) v = -32000;
    return static_cast<int16_t>(v >= 0 ? v + 0.5f : v - 0.5f);
  };
  FrameWriter m(MsgType::IMU_MOTION, nextSeq());
  m.i16(c16(imu_.axG() * 1000)).i16(c16(imu_.ayG() * 1000)).i16(c16(imu_.azG() * 1000))
      .i16(c16(imu_.gxDps() * 10)).i16(c16(imu_.gyDps() * 10)).i16(c16(imu_.gzDps() * 10)).u8(static_cast<uint8_t>(st));
  if (m.finish()) sink_.send(Channel::TELEMETRY, m.data(), m.size());
  FrameWriter a(MsgType::IMU_ATTITUDE, nextSeq());
  a.i16(c16(imu_.rollDeg() * 10)).i16(c16(imu_.pitchDeg() * 10)).i16(c16(imu_.yawDeg() * 10)).i16(c16(imu_.tempC() * 10))
      .u8(static_cast<uint8_t>(st)).u8(ok ? imu_.flags() : 0);
  if (a.finish()) sink_.send(Channel::TELEMETRY, a.data(), a.size());
}

void SmartDriveCore::sendPower(uint32_t nowMs) {
  lastPowerTxMs_ = nowMs;
  const auto cst = cur_.status(nowMs);
  const bool ok = cst == proto::SensorStatus::OK;
  FrameWriter w(MsgType::TELEMETRY_POWER, nextSeq());
  w.i16(ok ? cur_.averageMa() : static_cast<int16_t>(Special::CURRENT_NA))
      .i16(ok ? cur_.peakMa() : static_cast<int16_t>(Special::CURRENT_NA))
      .u8(static_cast<uint8_t>(cst))
      .u16(Special::VOLTAGE_NA)
      .u8(hwFlags(nowMs))
      .u8(static_cast<uint8_t>(driverStatus()))
      .u8(dtc_.count())
      .u8(protectionFlags(nowMs));
  if (w.finish()) sink_.send(Channel::TELEMETRY, w.data(), w.size());
}

}  // namespace bds

