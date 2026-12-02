// Системни сценарии на firmware ядрото (номерата T01..T40 съответстват на спецификацията, раздел 21).
#include <unity.h>

#include "../common/TestSupport.h"
#include "HardwareValidation.h"

using namespace bds;
using namespace testsupport;
using proto::State;

void setUp() {}
void tearDown() {}

static Features allSensors() {
  Features f;
  f.ultrasonic = f.servo = f.current = true;
  f.ultrasonicOnServo = true;  // старите радарни тестове: сензорът е върху сервото
  return f;
}

static void setMaxSpeed100(Rig& r) { r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, 1, 100); }

static void armedFullSpeed(Rig& r) {
  r.connect();
  r.hello();
  setMaxSpeed100(r);
  r.arm();
}

// ---------------------------------------------------------------- boot / connect
void test_T01_boot_without_motion() {
  Rig r;
  TEST_ASSERT_EQUAL(State::DISARMED, r.state());
  r.advance(500);
  TEST_ASSERT_FALSE(r.driver->enabled());
  TEST_ASSERT_EQUAL_FLOAT(0, r.driver->lastPercent(Side::LEFT));
  TEST_ASSERT_EQUAL_FLOAT(0, r.driver->lastPercent(Side::RIGHT));
}

void test_T02_ble_connect_without_motion() {
  Rig r;
  r.connect();
  r.hello();
  r.advance(300);
  TEST_ASSERT_EQUAL(State::CONNECTED, r.state());
  TEST_ASSERT_FALSE(r.driver->enabled());
  TEST_ASSERT_EQUAL_FLOAT(0, r.outL());
  TEST_ASSERT_EQUAL(1, r.sink.count(MsgType::DEVICE_INFO));
}

void test_T03_drive_without_arm_rejected() {
  Rig r;
  r.connect();
  r.hello();
  r.drive(100, 100);
  r.advance(100);
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::NOT_ARMED), r.sink.lastErrorCode());
  TEST_ASSERT_EQUAL_FLOAT(0, r.outL());
  TEST_ASSERT_EQUAL(State::CONNECTED, r.state());
}

void test_T04_arm_in_valid_state() {
  Rig r;
  r.connectAndArm();
  TEST_ASSERT_EQUAL(State::ARMED, r.state());
  TEST_ASSERT_TRUE(r.driver->enabled());
  TEST_ASSERT_TRUE(r.sink.hasEvent(SafetyEvent::ARMED));
}

void test_arm_requires_hello() {
  Rig r;
  r.connect();
  r.arm();
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::NO_HELLO), r.sink.lastErrorCode());
  TEST_ASSERT_EQUAL(State::CONNECTED, r.state());
}

// ---------------------------------------------------------------- directions (T05..T12)
struct DirCase {
  int8_t l, r;
  int sl, sr;
};

static void checkDirection(const DirCase& c) {
  Rig r;
  armedFullSpeed(r);
  r.driveFor(c.l, c.r, 1000);
  auto sign = [](float v) { return v > 0.5f ? 1 : (v < -0.5f ? -1 : 0); };
  TEST_ASSERT_EQUAL(c.sl, sign(r.outL()));
  TEST_ASSERT_EQUAL(c.sr, sign(r.outR()));
  TEST_ASSERT_EQUAL(c.sl, sign(r.driver->lastPercent(Side::LEFT)));
  TEST_ASSERT_EQUAL(c.sr, sign(r.driver->lastPercent(Side::RIGHT)));
  if (c.l != 0 || c.r != 0) TEST_ASSERT_EQUAL(State::DRIVING, r.state());
}

void test_T05_left_forward() { checkDirection({100, 0, 1, 0}); }
void test_T06_left_reverse() { checkDirection({-100, 0, -1, 0}); }
void test_T07_right_forward() { checkDirection({0, 100, 0, 1}); }
void test_T08_right_reverse() { checkDirection({0, -100, 0, -1}); }
void test_T09_both_forward() { checkDirection({100, 100, 1, 1}); }
void test_T10_both_reverse() { checkDirection({-100, -100, -1, -1}); }
void test_T11_left_rotation() { checkDirection({-100, 100, -1, 1}); }
void test_T12_right_rotation() { checkDirection({100, -100, 1, -1}); }

void test_T13_independent_left_right_stop() {
  Rig r;
  armedFullSpeed(r);
  r.driveFor(100, 100, 1000);
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 100, r.outL());
  r.driveFor(0, 100, 1000);  // отпуснат ляв бутон
  TEST_ASSERT_EQUAL_FLOAT(0, r.outL());
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 100, r.outR());
  r.driveFor(0, 0, 1000);
  TEST_ASSERT_EQUAL_FLOAT(0, r.outR());
  TEST_ASSERT_EQUAL(State::ARMED, r.state());
}

void test_T14_speed_limiting() {
  Rig r;
  r.connectAndArm();  // MAX_SPEED по подразбиране = 60
  r.driveFor(100, -100, 2000);
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 60, r.outL());
  TEST_ASSERT_FLOAT_WITHIN(0.5f, -60, r.outR());
}

void test_T15_acceleration_ramp() {
  Rig r;
  armedFullSpeed(r);  // ACCEL_RATE = 150 %/s
  r.drive(100, 100);
  r.advance(100);
  TEST_ASSERT_FLOAT_WITHIN(2.0f, 15, r.outL());
  r.drive(100, 100);
  r.advance(100);
  TEST_ASSERT_FLOAT_WITHIN(2.0f, 30, r.outL());
  r.driveFor(100, 100, 1000);
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 100, r.outL());
}

void test_T16_direction_reversal_is_safe() {
  Rig r;
  armedFullSpeed(r);
  r.driveFor(100, 100, 1000);
  float prev = r.outL();
  bool sawZero = false, sawWait = false;
  uint32_t zeroAt = 0, negAt = 0;
  for (int i = 0; i < 300; ++i) {
    if (i % 5 == 0) r.drive(-100, -100);
    r.advance(10);
    float o = r.outL();
    TEST_ASSERT_FALSE_MESSAGE(prev > 0.5f && o < -0.5f, "sign flipped without passing zero");
    if (o == 0 && !sawZero) {
      sawZero = true;
      zeroAt = r.now;
    }
    if (r.core->stateFlags(r.now) & proto::StateFlag::DIRECTION_CHANGE) sawWait = true;
    if (o < 0 && negAt == 0) negAt = r.now;
    prev = o;
  }
  TEST_ASSERT_TRUE(sawZero);
  TEST_ASSERT_TRUE(sawWait);
  TEST_ASSERT_TRUE(negAt - zeroAt >= 100);  // DIRECTION_DELAY_MS = 100
  TEST_ASSERT_FLOAT_WITHIN(0.5f, -100, r.outL());
}

// ---------------------------------------------------------------- rejection
void test_T17_invalid_command_rejection_in_core() {
  Rig r;
  r.connect();
  r.hello();
  uint8_t bad[] = {1, 0x10, 5, 0, 10, 10, 0, 0x00};  // грешен CRC
  r.core->onFrame(Channel::DRIVE, bad, sizeof(bad), r.now);
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::BAD_CRC), r.sink.lastErrorCode());
  uint8_t shortf[] = {1, 0x10};
  r.core->onFrame(Channel::DRIVE, shortf, sizeof(shortf), r.now);
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::BAD_LENGTH), r.sink.lastErrorCode());
  TEST_ASSERT_EQUAL(2, r.core->diagnostics().rxRejected);
}

void test_T18_protocol_version_mismatch() {
  Rig r;
  r.connect();
  Command c;
  c.version = 2;
  c.type = static_cast<uint8_t>(MsgType::HELLO);
  c.seq = 1;
  uint8_t buf[20];
  size_t n = encodeCommand(c, buf, sizeof(buf));
  r.core->onFrame(Channel::SYSTEM, buf, n, r.now);
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::UNSUPPORTED_VERSION), r.sink.lastErrorCode());
  TEST_ASSERT_FALSE(r.core->handshakeOk());
}

void test_wrong_channel_rejected_but_estop_always_works() {
  Rig r;
  r.connectAndArm();
  r.send(MsgType::DRIVE, Channel::SYSTEM, 0, 0, 50, 50);
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::WRONG_CHANNEL), r.sink.lastErrorCode());
  r.send(MsgType::EMERGENCY_STOP, Channel::TELEMETRY);
  TEST_ASSERT_EQUAL(State::EMERGENCY_STOP, r.state());
}

// ---------------------------------------------------------------- watchdog
void test_T19_command_watchdog_stops_within_timeout_plus_loop() {
  Rig r;
  armedFullSpeed(r);
  r.driveFor(100, 100, 1000);
  const uint32_t lastCmd = r.now - 50;  // последната DRIVE е подадена преди последните 50 ms
  // Спираме да изпращаме. Контролен цикъл 10 ms.
  uint32_t stoppedAt = 0;
  for (int i = 0; i < 100 && stoppedAt == 0; ++i) {
    r.advance(10);
    if (r.driver->lastPercent(Side::LEFT) == 0 && !r.driver->enabled()) stoppedAt = r.now;
  }
  TEST_ASSERT_TRUE(stoppedAt != 0);
  TEST_ASSERT_TRUE_MESSAGE(stoppedAt - lastCmd <= 350 + proto::Timing::ControlLoopMaxMs, "watchdog too slow");
  TEST_ASSERT_EQUAL(State::CONNECTED, r.state());
  TEST_ASSERT_EQUAL(1, r.core->diagnostics().watchdogTrips);
  TEST_ASSERT_TRUE(r.sink.hasEvent(SafetyEvent::WATCHDOG_TIMEOUT));
}

void test_T19b_heartbeat_does_not_keep_motion_alive() {
  Rig r;
  armedFullSpeed(r);
  r.driveFor(100, 100, 500);
  for (int i = 0; i < 10; ++i) {
    r.send(MsgType::HEARTBEAT, Channel::DRIVE);
    r.advance(100);
  }
  TEST_ASSERT_EQUAL_FLOAT(0, r.outL());
  TEST_ASSERT_EQUAL(State::CONNECTED, r.state());
}

void test_link_timeout_without_any_frames() {
  Rig r;
  r.connectAndArm();
  r.advance(2000);
  TEST_ASSERT_EQUAL(1, r.core->diagnostics().linkTimeouts);
  TEST_ASSERT_EQUAL(State::CONNECTED, r.state());
}

// ---------------------------------------------------------------- disconnect / estop
void test_T20_ble_disconnect_stops_immediately() {
  Rig r;
  armedFullSpeed(r);
  r.driveFor(100, 100, 1000);
  r.core->onClientDisconnected(r.now);
  TEST_ASSERT_EQUAL_FLOAT(0, r.driver->lastPercent(Side::LEFT));
  TEST_ASSERT_FALSE(r.driver->enabled());
  TEST_ASSERT_EQUAL(State::DISARMED, r.state());
}

void test_T21_emergency_stop_bypasses_ramp() {
  Rig r;
  armedFullSpeed(r);
  r.driveFor(100, 100, 1000);
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 100, r.outL());
  r.send(MsgType::EMERGENCY_STOP, Channel::DRIVE);
  // Без нито един tick: изходите вече са 0.
  TEST_ASSERT_EQUAL_FLOAT(0, r.outL());
  TEST_ASSERT_EQUAL_FLOAT(0, r.driver->lastPercent(Side::LEFT));
  TEST_ASSERT_FALSE(r.driver->enabled());
  TEST_ASSERT_EQUAL(State::EMERGENCY_STOP, r.state());
}

void test_T22_emergency_stop_latch() {
  Rig r;
  armedFullSpeed(r);
  r.driveFor(80, 80, 500);
  r.send(MsgType::EMERGENCY_STOP, Channel::DRIVE);
  r.drive(80, 80);
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::ESTOP_LATCHED), r.sink.lastErrorCode());
  r.advance(300);
  r.arm();
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::ESTOP_LATCHED), r.sink.lastErrorCode());
  TEST_ASSERT_EQUAL(State::EMERGENCY_STOP, r.state());
  // Прекъсване на връзката НЕ изчиства latch.
  r.core->onClientDisconnected(r.now);
  r.connect();
  r.hello();
  TEST_ASSERT_EQUAL(State::EMERGENCY_STOP, r.state());
  r.send(MsgType::CLEAR_FAULT);
  TEST_ASSERT_EQUAL(State::CONNECTED, r.state());
  r.drive(80, 80);  // все още не е ARM
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::NOT_ARMED), r.sink.lastErrorCode());
  r.arm();
  TEST_ASSERT_EQUAL(State::ARMED, r.state());
  r.advance(100);
  TEST_ASSERT_EQUAL_FLOAT(0, r.outL());  // старата скорост НЕ се възстановява
}

void test_T23_reconnect_without_automatic_motion() {
  Rig r;
  armedFullSpeed(r);
  r.driveFor(100, 100, 600);
  r.core->onClientDisconnected(r.now);
  r.advance(500);
  r.connect();
  r.hello();
  r.advance(500);
  TEST_ASSERT_EQUAL(State::CONNECTED, r.state());
  TEST_ASSERT_EQUAL_FLOAT(0, r.outL());
  r.drive(100, 100);
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::NOT_ARMED), r.sink.lastErrorCode());
}

void test_T24_stop_command_requires_neutral() {
  Rig r;
  armedFullSpeed(r);
  r.driveFor(100, 100, 1000);
  r.send(MsgType::STOP, Channel::DRIVE);
  TEST_ASSERT_EQUAL(State::STOPPED, r.state());
  r.driveFor(100, 100, 2000);  // задържан бутон след STOP -> игнорира се
  TEST_ASSERT_EQUAL_FLOAT(0, r.outL());
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::NEUTRAL_REQUIRED), r.sink.lastErrorCode());
  r.drive(0, 0);
  TEST_ASSERT_EQUAL(State::ARMED, r.state());
  r.driveFor(100, 100, 1000);
  TEST_ASSERT_TRUE(r.outL() > 50);
}

void test_hello_while_armed_disarms() {
  Rig r;
  r.connectAndArm();
  r.hello();
  TEST_ASSERT_EQUAL(State::CONNECTED, r.state());
}

void test_stale_drive_sequence_rejected_and_rollover_accepted() {
  Rig r;
  armedFullSpeed(r);
  r.seq = 65534;
  r.drive(50, 50);  // 65534
  r.drive(50, 50);  // 65535
  r.drive(60, 60);  // 0 (rollover) -> приема се
  TEST_ASSERT_EQUAL(60, r.core->commandLeft());
  r.seq = 65535;  // стара команда
  r.drive(10, 10);
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::STALE_SEQUENCE), r.sink.lastErrorCode());
  TEST_ASSERT_EQUAL(60, r.core->commandLeft());
}

// ---------------------------------------------------------------- sensors / obstacle
void test_T27_sensor_timeout() {
  Rig r(allSensors());
  for (int i = 0; i < 6; ++i) {
    r.core->onUltrasonicSample(r.now, -1);
    r.advance(60);
  }
  TEST_ASSERT_EQUAL(proto::SensorStatus::TIMEOUT, r.core->ultrasonic().status(r.now));
}

void test_T28_invalid_sensor_data() {
  Rig r(allSensors());
  r.core->onUltrasonicSample(r.now, 500);  // над 400 cm
  r.core->onUltrasonicSample(r.now, 1);    // под 2 cm
  TEST_ASSERT_FALSE(r.core->ultrasonic().hasFresh(r.now));
  for (float v : {100.f, 101.f, 3.f, 99.f, 100.f}) r.core->onUltrasonicSample(r.now, v);  // 3 cm е шум
  TEST_ASSERT_FLOAT_WITHIN(1.0f, 100, r.core->ultrasonic().distanceCm());
  r.advance(400);  // без нови проби -> STALE
  TEST_ASSERT_EQUAL(proto::SensorStatus::STALE, r.core->ultrasonic().status(r.now));
}

void test_T29_obstacle_protection() {
  Rig r(allSensors());
  r.connect();
  r.hello();
  setMaxSpeed100(r);
  r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, 8, 1);
  r.arm();
  auto feed = [&](float cm) {
    for (int i = 0; i < 5; ++i) r.core->onUltrasonicSample(r.now, cm);
  };
  // Обектът е на 10 cm -> напред е блокирано
  for (int i = 0; i < 20; ++i) {
    feed(10);
    r.drive(100, 100);
    r.advance(50);
  }
  TEST_ASSERT_EQUAL_FLOAT(0, r.outL());
  TEST_ASSERT_TRUE(r.core->obstacleBlocking());
  // Назад е разрешено
  for (int i = 0; i < 20; ++i) {
    feed(10);
    r.drive(-100, -100);
    r.advance(50);
  }
  TEST_ASSERT_TRUE(r.outL() < -50);
  // Въртене на място е разрешено
  auto g = r.core->obstacleGate(-100, 100, r.now);
  TEST_ASSERT_FALSE(g.blocking);
  // Зона на предупреждение (20..50 cm) -> ограничение 50%
  feed(35);
  g = r.core->obstacleGate(100, 100, r.now);
  TEST_ASSERT_TRUE(g.warning);
  TEST_ASSERT_EQUAL(50, g.left);
  // Без актуално измерване -> консервативно блокиране
  r.advance(500);
  g = r.core->obstacleGate(100, 100, r.now);
  TEST_ASSERT_TRUE(g.blocking);
  // Аварийното спиране работи при блокиране
  r.send(MsgType::EMERGENCY_STOP, Channel::DRIVE);
  TEST_ASSERT_EQUAL(State::EMERGENCY_STOP, r.state());
}

void test_obstacle_blocks_when_sensor_not_forward() {
  Rig r(allSensors());
  r.connect();
  r.hello();
  r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, 8, 1);
  r.send(MsgType::SET_SERVO_ANGLE, Channel::SYSTEM, 140);
  r.advance(1000);
  for (int i = 0; i < 5; ++i) r.core->onUltrasonicSample(r.now, 150);
  auto g = r.core->obstacleGate(100, 100, r.now);
  TEST_ASSERT_TRUE(g.blocking);  // 150 cm, но сензорът гледа настрани
}

// ---------------------------------------------------------------- configuration
void test_T30_configuration_persistence() {
  Rig r;
  r.connect();
  r.hello();
  r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, 4, -7);  // TRIM
  TEST_ASSERT_EQUAL(-7, r.core->settings().get().trim());
  r.rebuild();
  TEST_ASSERT_EQUAL(-7, r.core->settings().get().trim());
  // Повредени данни -> стойности по подразбиране + събитие
  r.store.corrupt();
  r.rebuild();
  TEST_ASSERT_EQUAL(0, r.core->settings().get().trim());
}

void test_T31_configuration_rejected_while_armed() {
  Rig r;
  r.connectAndArm();
  r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, 1, 100);
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::REQUIRES_DISARMED), r.sink.lastErrorCode());
  TEST_ASSERT_EQUAL(60, r.core->settings().get().maxSpeed());
}

void test_config_range_and_combination_validation() {
  Rig r;
  r.connect();
  r.hello();
  r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, 1, 150);
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::OUT_OF_RANGE), r.sink.lastErrorCode());
  r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, 9, 60);  // stop 60 >= warn 50
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::INVALID_COMBINATION), r.sink.lastErrorCode());
  r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, 99, 1);
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::UNKNOWN_PARAM), r.sink.lastErrorCode());
  r.sink.clear();
  r.send(MsgType::GET_CONFIGURATION, Channel::SYSTEM, 255);
  TEST_ASSERT_EQUAL(proto::kParamCount, r.sink.count(MsgType::CONFIG_VALUE));
}

void test_T32_missing_optional_sensors() {
  Rig r;  // без сензори
  r.connect();
  r.hello();
  r.send(MsgType::SET_SERVO_ANGLE, Channel::SYSTEM, 90);
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::UNAVAILABLE), r.sink.lastErrorCode());
  r.send(MsgType::SENSOR_SCAN, Channel::SYSTEM, 1);
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::UNAVAILABLE), r.sink.lastErrorCode());
  r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, 8, 1);
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::UNAVAILABLE), r.sink.lastErrorCode());
  r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, 240, 1);
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::UNAVAILABLE), r.sink.lastErrorCode());
  r.sink.clear();
  r.advance(250);
  auto f = r.sink.last(MsgType::TELEMETRY_SENSORS);
  TEST_ASSERT_NOT_NULL(f);
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, rdU16(&f->bytes[4]));                              // разстояние N/A
  TEST_ASSERT_EQUAL(static_cast<int>(proto::SensorStatus::NOT_INSTALLED), f->bytes[6]);
  TEST_ASSERT_EQUAL(255, f->bytes[7]);                                               // серво N/A
  TEST_ASSERT_EQUAL_HEX16(0x7FFF, rdU16(&f->bytes[8]));                              // ток N/A
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, rdU16(&f->bytes[11]));                             // напрежение N/A
  // Движението работи и без сензори
  r.arm();
  r.driveFor(100, 100, 500);
  TEST_ASSERT_TRUE(r.outL() > 0);
}

void test_T33_safe_hardware_profile_never_touches_gpio() {
  VirtualMotorDriver safe(proto::HwProfile::SAFE_NO_MOTORS);
  Rig r(Features{}, &safe);
  r.connectAndArm();
  r.driveFor(100, -100, 1000);
  TEST_ASSERT_TRUE(r.hal.ops.empty());
  TEST_ASSERT_TRUE(r.hal.channelPin.empty());
  TEST_ASSERT_FALSE(safe.isPhysical());
  TEST_ASSERT_EQUAL(0, r.core->capabilities() & proto::Cap::PHYSICAL_MOTORS);
  // Логиката работи (виртуални изходи)
  TEST_ASSERT_TRUE(safe.lastPercent(Side::LEFT) > 0);
}

void test_T36_telemetry_is_periodic() {
  Rig r;
  r.connect();
  r.sink.clear();
  r.advance(1000);
  int n = r.sink.count(MsgType::TELEMETRY_STATE);
  TEST_ASSERT_TRUE(n >= 9 && n <= 11);
  TEST_ASSERT_TRUE(r.sink.count(MsgType::TELEMETRY_SENSORS) >= 4);
  TEST_ASSERT_TRUE(r.sink.count(MsgType::DIAGNOSTICS) >= 1);
}

void test_T38_firmware_restart_recovery() {
  Rig r;
  armedFullSpeed(r);
  r.driveFor(100, 100, 1000);
  r.rebuild();  // рестарт
  TEST_ASSERT_EQUAL(State::DISARMED, r.state());
  r.advance(500);
  TEST_ASSERT_EQUAL_FLOAT(0, r.outL());
  TEST_ASSERT_FALSE(r.driver->enabled());
}

void test_T39_motor_driver_unavailable() {
  CustomDriverPlaceholder custom;
  Rig r(Features{}, &custom);
  TEST_ASSERT_EQUAL(State::FAULT, r.state());
  TEST_ASSERT_EQUAL(FaultCode::MOTOR_DRIVER_UNAVAILABLE, r.core->fault());
  r.connect();
  r.hello();
  r.arm();
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::FAULT_ACTIVE), r.sink.lastErrorCode());
  r.send(MsgType::CLEAR_FAULT);
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::FAULT_ACTIVE), r.sink.lastErrorCode());
  TEST_ASSERT_EQUAL(State::FAULT, r.state());
}

void test_T40_invalid_hardware_configuration() {
  MotorPinMap m;
  m.left = {25, 26, 27, 0, 1};
  m.right = {32, 33, 7, 2, 3};  // GPIO7 = flash
  m.enable = 23;
  SensorPins s;
  auto res = validateHardware(&m, true, false, s, false, false, false);
  TEST_ASSERT_FALSE(res.ok);
  TEST_ASSERT_EQUAL(7, res.pin);

  m.right.pwm = 34;  // само вход
  TEST_ASSERT_FALSE(validateHardware(&m, true, false, s, false, false, false).ok);
  m.right.pwm = 25;  // дублиран
  TEST_ASSERT_FALSE(validateHardware(&m, true, false, s, false, false, false).ok);
  m.right.pwm = 14;
  m.right.pwmChannelA = 0;  // дублиран LEDC канал
  TEST_ASSERT_FALSE(validateHardware(&m, true, false, s, false, false, false).ok);
  m.right.pwmChannelA = 1;
  TEST_ASSERT_TRUE(validateHardware(&m, true, false, s, false, false, false).ok);
  s.servo = 13;
  s.servoPwmChannel = 1;  // същият таймер като моторите
  TEST_ASSERT_FALSE(validateHardware(&m, true, false, s, false, true, false).ok);
  s.servoPwmChannel = 6;
  s.currentAdc = 4;  // ADC2
  TEST_ASSERT_FALSE(validateHardware(&m, true, false, s, false, true, true).ok);

  // Ядрото с невалидна конфигурация -> FAULT, без да пипа изводите.
  FakeHal hal;
  FakeSink sink;
  MemorySettingsStore store;
  Tb6612Driver drv(hal, m);
  CoreConfig cfg;
  cfg.profile = proto::HwProfile::TB6612FNG;
  cfg.hwValidation = {false, "test", 7};
  SmartDriveCore core(drv, store, sink, &hal, cfg);
  core.begin(0);
  TEST_ASSERT_EQUAL(State::FAULT, core.state());
  TEST_ASSERT_EQUAL(FaultCode::INVALID_HW_CONFIG, core.fault());
  TEST_ASSERT_TRUE(hal.ops.empty());
}

void test_simulated_motor_fault() {
  Rig r;
  armedFullSpeed(r);
  r.driveFor(100, 100, 500);
  r.core->reportMotorDriverFault(r.now);
  TEST_ASSERT_EQUAL(State::FAULT, r.state());
  TEST_ASSERT_EQUAL_FLOAT(0, r.outL());
  r.send(MsgType::CLEAR_FAULT);
  TEST_ASSERT_EQUAL(State::CONNECTED, r.state());
}

void test_radar_scan_only_when_stopped() {
  Rig r(allSensors());
  r.connect();
  r.hello();
  setMaxSpeed100(r);
  r.arm();
  r.driveFor(100, 100, 300);
  r.send(MsgType::SENSOR_SCAN, Channel::SYSTEM, 1);
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::INVALID_STATE), r.sink.lastErrorCode());
  r.driveFor(0, 0, 1500);
  r.send(MsgType::SENSOR_SCAN, Channel::SYSTEM, 1);
  TEST_ASSERT_TRUE(r.core->servo().scanning());
  // Сканиране с подаване на измервания -> RADAR_POINT кадри
  r.sink.clear();
  for (int i = 0; i < 300; ++i) {
    r.core->onUltrasonicSample(r.now, 80);
    r.drive(0, 0);
    r.advance(50);
  }
  TEST_ASSERT_TRUE(r.sink.count(MsgType::RADAR_POINT) >= 8);
  // Команда за движение прекратява сканирането
  r.send(MsgType::SENSOR_SCAN, Channel::SYSTEM, 1);
  r.drive(50, 50);
  TEST_ASSERT_FALSE(r.core->servo().scanning());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_T01_boot_without_motion);
  RUN_TEST(test_T02_ble_connect_without_motion);
  RUN_TEST(test_T03_drive_without_arm_rejected);
  RUN_TEST(test_T04_arm_in_valid_state);
  RUN_TEST(test_arm_requires_hello);
  RUN_TEST(test_T05_left_forward);
  RUN_TEST(test_T06_left_reverse);
  RUN_TEST(test_T07_right_forward);
  RUN_TEST(test_T08_right_reverse);
  RUN_TEST(test_T09_both_forward);
  RUN_TEST(test_T10_both_reverse);
  RUN_TEST(test_T11_left_rotation);
  RUN_TEST(test_T12_right_rotation);
  RUN_TEST(test_T13_independent_left_right_stop);
  RUN_TEST(test_T14_speed_limiting);
  RUN_TEST(test_T15_acceleration_ramp);
  RUN_TEST(test_T16_direction_reversal_is_safe);
  RUN_TEST(test_T17_invalid_command_rejection_in_core);
  RUN_TEST(test_T18_protocol_version_mismatch);
  RUN_TEST(test_wrong_channel_rejected_but_estop_always_works);
  RUN_TEST(test_T19_command_watchdog_stops_within_timeout_plus_loop);
  RUN_TEST(test_T19b_heartbeat_does_not_keep_motion_alive);
  RUN_TEST(test_link_timeout_without_any_frames);
  RUN_TEST(test_T20_ble_disconnect_stops_immediately);
  RUN_TEST(test_T21_emergency_stop_bypasses_ramp);
  RUN_TEST(test_T22_emergency_stop_latch);
  RUN_TEST(test_T23_reconnect_without_automatic_motion);
  RUN_TEST(test_T24_stop_command_requires_neutral);
  RUN_TEST(test_hello_while_armed_disarms);
  RUN_TEST(test_stale_drive_sequence_rejected_and_rollover_accepted);
  RUN_TEST(test_T27_sensor_timeout);
  RUN_TEST(test_T28_invalid_sensor_data);
  RUN_TEST(test_T29_obstacle_protection);
  RUN_TEST(test_obstacle_blocks_when_sensor_not_forward);
  RUN_TEST(test_T30_configuration_persistence);
  RUN_TEST(test_T31_configuration_rejected_while_armed);
  RUN_TEST(test_config_range_and_combination_validation);
  RUN_TEST(test_T32_missing_optional_sensors);
  RUN_TEST(test_T33_safe_hardware_profile_never_touches_gpio);
  RUN_TEST(test_T36_telemetry_is_periodic);
  RUN_TEST(test_T38_firmware_restart_recovery);
  RUN_TEST(test_T39_motor_driver_unavailable);
  RUN_TEST(test_T40_invalid_hardware_configuration);
  RUN_TEST(test_simulated_motor_fault);
  RUN_TEST(test_radar_scan_only_when_stopped);
  return UNITY_END();
}
