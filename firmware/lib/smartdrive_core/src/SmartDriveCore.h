// BDS SmartDrive 4WD — Application Controller (ядро).
//
// Обединява: Protocol Parser, System State Manager, Safety Controller, Command Watchdog,
// Motor Controller, сензорите, Telemetry Manager, Diagnostics Manager, Calibration Manager и
// Persistent Settings Manager. Не зависи от Arduino — изпълнява се на ESP32 и в native тестове.
//
// Нишки: всички методи се викат от ЕДНА нишка (Arduino loop). BLE callback-ите на ESP32
// само слагат кадри в опашка (виж firmware/src/BleManager.cpp).
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "Hal.h"
#include "HardwareValidation.h"
#include "Imu.h"
#include "MotorController.h"
#include "MotorDriver.h"
#include "Protocol.h"
#include "Sensors.h"
#include "Settings.h"
#include "StateMachine.h"

namespace bds {

using proto::Channel;
using proto::ErrorCode;
using proto::FaultCode;
using proto::MsgType;
using proto::SafetyEvent;

class IFrameSink {
 public:
  virtual ~IFrameSink() = default;
  virtual void send(Channel ch, const uint8_t* data, size_t len) = 0;
};

struct Features {
  bool ultrasonic = false;
  bool servo = false;
  bool current = false;
  bool voltage = false;  // няма схема за напрежение -> винаги false в реален хардуер
  bool imu = false;      // MPU6050 (I2C)
  bool ultrasonicOnServo = false;  // HC-SR04 монтиран върху SG90 (иначе неподвижно напред)
  bool actuatorTestsUnlocked = false;  // -DBDS_ALLOW_ACTUATOR_TESTS=1
};

struct Diagnostics {
  uint32_t rxOk = 0;
  uint32_t rxRejected = 0;
  uint32_t watchdogTrips = 0;
  uint32_t estopCount = 0;
  uint32_t linkTimeouts = 0;
  uint32_t driveCommands = 0;
  uint32_t telemetrySent = 0;
  ErrorCode lastError = ErrorCode::OK;
  FaultCode lastFault = FaultCode::NONE;
};

// Ограничения за ТЕСТОВ firmware на стенд (колелата във въздуха). По подразбиране са изключени.
struct BenchLimits {
  uint8_t maxOutputPct = 100;  // твърд таван на PWM към драйвера (%)
  uint16_t maxPulseMs = 0;     // максимална продължителност на непрекъснато движение; 0 = без ограничение
  uint16_t cooldownMs = 0;     // пауза след прекъснат импулс, преди да е разрешен нов
  bool active() const { return maxOutputPct < 100 || maxPulseMs != 0; }
};

struct CoreConfig {
  proto::HwProfile profile = proto::HwProfile::SAFE_NO_MOTORS;
  Features features;
  uint32_t deviceId = 0;
  HwValidationResult hwValidation;  // резултат от validateHardware()
  bool motorsLocked = true;         // физическите изходи са хардуерно заключени (виж HardwareLockedDriver)
  BenchLimits bench;                // тестов режим: ограничена мощност и кратки импулси
};

class SmartDriveCore {
 public:
  SmartDriveCore(IMotorDriver& driver, ISettingsStore& store, IFrameSink& sink, IHal* hal, const CoreConfig& cfg,
                 int8_t servoPin = kNoPin, uint8_t servoChannel = 6, ILogger* logger = nullptr);

  // Стартиране: зарежда настройки, инициализира драйвера в безопасно състояние -> DISARMED или FAULT.
  void begin(uint32_t nowMs);

  // BLE събития
  void onClientConnected(uint32_t nowMs);
  void onClientDisconnected(uint32_t nowMs);
  void onFrame(Channel ch, const uint8_t* data, size_t len, uint32_t nowMs);

  // Сензорни входове (от хардуерния слой или симулатора)
  void onUltrasonicSample(uint32_t nowMs, float cm) { us_.addSample(nowMs, cm); }
  void onCurrentSampleMv(uint32_t nowMs, float pinMv) { cur_.addSampleMv(nowMs, pinMv); }
  void onImuSample(uint32_t nowMs, const ImuRaw& raw) { imu_.addSample(nowMs, raw); }
  void onImuError(uint32_t nowMs) { imu_.reportCommError(nowMs); }
  void onImuIdentityFailure() { imu_.reportIdentityFailure(); }
  // Симулиран отказ на драйвера (SIMULATION) или реален сигнал за грешка (nFAULT), ако е свързан.
  void reportMotorDriverFault(uint32_t nowMs);

  // Контролен цикъл. Викайте възможно най-често (поне на всеки 10 ms).
  void tick(uint32_t nowMs);

  // Състояние (за телеметрия, тестове и сериен лог)
  proto::State state() const { return sm_.state(); }
  FaultCode fault() const { return fault_; }
  bool connected() const { return connected_; }
  bool handshakeOk() const { return handshake_; }
  bool estopLatched() const { return sm_.state() == proto::State::EMERGENCY_STOP; }
  const MotorController& motors() const { return motors_; }
  const Diagnostics& diagnostics() const { return diag_; }
  const SettingsManager& settings() const { return settings_; }
  const UltrasonicManager& ultrasonic() const { return us_; }
  const ServoController& servo() const { return servo_; }
  const CurrentSensorManager& current() const { return cur_; }
  const ImuManager& imu() const { return imu_; }
  const DtcManager& dtcs() const { return dtc_; }
  uint8_t hwFlags(uint32_t nowMs) const;
  uint8_t protectionFlags(uint32_t nowMs) const;
  proto::DriverStatus driverStatus() const;
  bool overcurrentWarning() const { return overWarn_; }
  bool stallSuspected() const { return stall_; }
  bool obstacleBlocking() const { return obstacleBlocking_; }
  bool obstacleWarning() const { return obstacleWarning_; }
  int8_t commandLeft() const { return cmdLeft_; }
  int8_t commandRight() const { return cmdRight_; }
  uint8_t capabilities() const;
  uint8_t stateFlags(uint32_t nowMs) const;
  // HC-SR04 е неподвижно напред, освен ако изрично е монтиран върху сервото.
  bool sensorForwardFacing() const { return !features_.ultrasonicOnServo || !features_.servo || servo_.isForward(); }

  // Изчислява разрешените стойности при защита от препятствия (публично за тестове).
  struct Gate {
    int left;
    int right;
    bool blocking;
    bool warning;
  };
  Gate obstacleGate(int left, int right, uint32_t nowMs) const;

  void sendTelemetryNow(uint32_t nowMs);

 private:
  void handle(Channel ch, const Command& c, uint32_t nowMs);
  void handleDrive(const Command& c, uint32_t nowMs);
  void handleSetConfig(const Command& c, uint32_t nowMs);
  void reject(const Command& c, ErrorCode e, uint32_t nowMs);
  void ack(const Command& c);
  void enterFault(FaultCode f, uint32_t nowMs);
  void emergencyStop(uint32_t nowMs, proto::Dtc reason = proto::Dtc::B0400, SafetyEvent ev = SafetyEvent::EMERGENCY_STOP);
  void handleActuatorTest(const Command& c, uint32_t nowMs);
  void updateImuSafety(uint32_t nowMs);
  void updateCurrentSafety(uint32_t nowMs);
  void raiseDtc(proto::Dtc d, uint32_t nowMs, bool active = true);
  FreezeFrame snapshot(uint32_t nowMs) const;
  void sendImu(uint32_t nowMs);
  void sendPower(uint32_t nowMs);
  void sendDtcs();
  void sendDtc(uint8_t id);
  void disarm(proto::State to, SafetyEvent ev, uint32_t nowMs);
  void event(SafetyEvent ev);
  void sendDeviceInfo();
  void sendConfigValue(uint8_t id);
  void sendSensors(uint32_t nowMs);
  void sendState(uint32_t nowMs);
  void sendDiagnostics();
  void sendRadarPoint(uint32_t nowMs);
  void applySettings();
  void updateMotionState(uint32_t nowMs);
  bool faultCauseActive() const;
  void log(const char* msg);
  uint16_t nextSeq() { return txSeq_++; }

  IMotorDriver& driver_;
  IFrameSink& sink_;
  ILogger* logger_;
  CoreConfig cfg_;
  Features features_;
  SettingsManager settings_;
  StateMachine sm_;
  CommandWatchdog wd_;
  MotorController motors_;
  UltrasonicManager us_;
  CurrentSensorManager cur_;
  ServoController servo_;
  ImuManager imu_;
  DtcManager dtc_;
  Diagnostics diag_;

  FaultCode fault_ = FaultCode::NONE;
  bool connected_ = false;
  bool handshake_ = false;
  bool haveDriveSeq_ = false;
  uint16_t lastDriveSeq_ = 0;
  uint32_t lastRxMs_ = 0;
  bool linkTimedOut_ = false;
  int8_t cmdLeft_ = 0, cmdRight_ = 0;
  bool brakeOnZero_ = false;
  bool obstacleBlocking_ = false;
  bool obstacleWarning_ = false;
  uint16_t txSeq_ = 0;
  uint32_t bootMs_ = 0;
  uint32_t lastStateTxMs_ = 0, lastSensorTxMs_ = 0, lastDiagTxMs_ = 0;
  uint32_t lastDriveErrorMs_ = 0;
  int lastServoTarget_ = -1;
  bool currentCalPending_ = false;
  bool imuCalPending_ = false;
  uint32_t lastImuTxMs_ = 0, lastPowerTxMs_ = 0;
  // защити
  bool imuLost_ = false, tiltWarnSeen_ = false, tiltStopSeen_ = false, rolloverSeen_ = false;
  bool overWarn_ = false, stall_ = false, curFaultSeen_ = false, usFailSeen_ = false;
  uint32_t overSinceMs_ = 0, stallSinceMs_ = 0;
  // actuator test (импулс)
  uint32_t pulseUntilMs_ = 0;
  int8_t pulseL_ = 0, pulseR_ = 0;
  // тестов режим (BenchLimits)
  bool benchMoving_ = false;
  uint32_t benchStartMs_ = 0, benchHoldUntilMs_ = 0;
  uint32_t benchCutCount_ = 0;

 public:
  uint32_t benchCutCount() const { return benchCutCount_; }
  bool benchCooldown(uint32_t nowMs) const { return static_cast<int32_t>(benchHoldUntilMs_ - nowMs) > 0; }
};

}  // namespace bds
