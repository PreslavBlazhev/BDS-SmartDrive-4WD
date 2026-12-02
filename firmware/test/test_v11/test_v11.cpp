// v1.1: MPU6050, наклон/преобръщане, удар, загуба на сензора, L293D, хардуерно заключване, токова защита,
// ADC, DTC/freeze frame, actuator tests, безопасен старт, неподвижен HC-SR04.
#include <math.h>
#include <unity.h>

#include "../common/TestSupport.h"

using namespace bds;
using namespace testsupport;
using proto::State;

void setUp() {}
void tearDown() {}

static ImuRaw rawFromAngles(float rollDeg, float pitchDeg, float extraAxG = 0.f, float gzDps = 0.f) {
  const float r = rollDeg / 57.2958f, p = pitchDeg / 57.2958f;
  ImuRaw raw;
  raw.ax = static_cast<int16_t>((-sinf(p) + extraAxG) * ImuManager::kAccelLsbPerG);
  raw.ay = static_cast<int16_t>(sinf(r) * cosf(p) * ImuManager::kAccelLsbPerG);
  raw.az = static_cast<int16_t>(cosf(r) * cosf(p) * ImuManager::kAccelLsbPerG);
  raw.gz = static_cast<int16_t>(gzDps * ImuManager::kGyroLsbPerDps);
  raw.temp = static_cast<int16_t>((25.f - 36.53f) * 340.f);
  return raw;
}

static Features imuFeatures() {
  Features f;
  f.imu = true;
  return f;
}

static void feedImu(Rig& r, float roll, float pitch, uint32_t ms, float extraAx = 0.f) {
  for (uint32_t t = 0; t < ms; t += 10) {
    r.core->onImuSample(r.now, rawFromAngles(roll, pitch, extraAx));
    if (r.core->state() == State::ARMED || r.core->state() == State::DRIVING) r.drive(r.core->commandLeft(), r.core->commandRight());
    r.advance(10);
  }
}

// Движение с едновременно подаване на IMU проби (иначе firmware правилно засича загубен IMU).
static void driveWithImu(Rig& r, int8_t l, int8_t rr, uint32_t ms, float roll = 0, float pitch = 0) {
  for (uint32_t t = 0; t < ms; t += 10) {
    r.core->onImuSample(r.now, rawFromAngles(roll, pitch));
    if (t % 50 == 0) r.drive(l, rr);
    r.advance(10);
  }
}

// ---------------------------------------------------------------- IMU manager
void test_imu_level_and_angles() {
  ImuManager imu(true);
  imu.addSample(0, rawFromAngles(0, 0));
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 0, imu.rollDeg());
  TEST_ASSERT_FLOAT_WITHIN(0.5f, 0, imu.pitchDeg());
  TEST_ASSERT_FLOAT_WITHIN(0.02f, 1.0f, imu.azG());
  TEST_ASSERT_FLOAT_WITHIN(0.2f, 25.f, imu.tempC());
  ImuManager t(true);
  t.addSample(0, rawFromAngles(30, -15));
  TEST_ASSERT_FLOAT_WITHIN(1.0f, 30, t.rollDeg());
  TEST_ASSERT_FLOAT_WITHIN(1.0f, -15, t.pitchDeg());
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 36.53f, ImuManager::tempFromRaw(0));
}

void test_imu_complementary_filter_converges_and_yaw_is_relative() {
  ImuManager imu(true);
  for (uint32_t t = 0; t <= 3000; t += 10) imu.addSample(t, rawFromAngles(20, 0));
  TEST_ASSERT_FLOAT_WITHIN(1.0f, 20, imu.rollDeg());
  ImuManager y(true);
  for (uint32_t t = 0; t <= 1000; t += 10) y.addSample(t, rawFromAngles(0, 0, 0, 90));
  TEST_ASSERT_FLOAT_WITHIN(5.f, 90, y.yawDeg());  // интегриране на gz (относително)
  TEST_ASSERT_TRUE(y.flags() & proto::ImuFlag::YAW_RELATIVE);
}

void test_imu_tilt_and_rollover_detection() {
  ImuManager imu(true);
  MemorySettingsStore st;
  SettingsManager sm(st);
  imu.configure(sm.get());  // 20 / 35 / 60
  imu.addSample(0, rawFromAngles(25, 0));
  TEST_ASSERT_TRUE(imu.tiltWarning());
  TEST_ASSERT_FALSE(imu.tiltStop());
  ImuManager b(true);
  b.configure(sm.get());
  b.addSample(0, rawFromAngles(0, 40));
  TEST_ASSERT_TRUE(b.tiltStop());
  ImuManager c(true);
  c.configure(sm.get());
  c.addSample(0, rawFromAngles(180, 0));  // обърната
  TEST_ASSERT_TRUE(c.rollover());
}

void test_imu_impact_and_harsh_events() {
  ImuManager imu(true);
  MemorySettingsStore st;
  SettingsManager sm(st);
  imu.configure(sm.get());
  imu.addSample(0, rawFromAngles(0, 0));
  ImuRaw hit = rawFromAngles(0, 0, 3.0f);  // 3 g напред
  imu.addSample(10, hit);
  TEST_ASSERT_TRUE(imu.takeImpact());
  TEST_ASSERT_FALSE(imu.takeImpact());  // еднократно
  ImuManager h(true);
  h.configure(sm.get());
  for (uint32_t t = 0; t < 200; t += 10) h.addSample(t, rawFromAngles(0, 0, -0.8f));  // рязко спиране
  TEST_ASSERT_TRUE(h.takeHarshBrake());
  TEST_ASSERT_FALSE(h.takeHarshAccel());
}

void test_imu_calibration_and_motion_rejection() {
  ImuManager imu(true);
  imu.beginCalibration(0);
  TEST_ASSERT_EQUAL(proto::SensorStatus::CALIBRATING, imu.status(5));
  ImuRaw r = rawFromAngles(0, 0);
  r.gx = 120;  // постоянен bias на жироскопа
  r.ax = 200;  // отместване на акселерометъра
  for (uint32_t t = 0; t <= 1000; t += 10) imu.addSample(t, r);
  int16_t b[6];
  bool ok = false;
  TEST_ASSERT_TRUE(imu.pollCalibration(1000, b, ok));
  TEST_ASSERT_TRUE(ok);
  TEST_ASSERT_EQUAL(120, b[0]);
  TEST_ASSERT_EQUAL(200, b[3]);
  TEST_ASSERT_INT_WITHIN(2, 0, b[5]);
  TEST_ASSERT_TRUE(imu.calibrated());
  imu.addSample(1010, r);
  TEST_ASSERT_FLOAT_WITHIN(0.05f, 0, imu.gxDps());
  // движение по време на калибрация -> отказ
  ImuManager m(true);
  m.beginCalibration(0);
  for (uint32_t t = 0; t <= 1000; t += 10) m.addSample(t, rawFromAngles(0, 0, 0, t == 500 ? 200.f : 0.f));
  TEST_ASSERT_TRUE(m.pollCalibration(1000, b, ok));
  TEST_ASSERT_FALSE(ok);
  TEST_ASSERT_FALSE(m.calibrated());
}

void test_imu_disconnect_and_health() {
  ImuManager imu(true);
  TEST_ASSERT_EQUAL(proto::SensorStatus::WAITING, imu.status(0));
  imu.addSample(0, rawFromAngles(0, 0));
  TEST_ASSERT_EQUAL(proto::SensorStatus::OK, imu.status(50));
  TEST_ASSERT_EQUAL(proto::SensorStatus::STALE, imu.status(500));
  for (int i = 0; i < 5; ++i) imu.reportCommError(600 + i);
  TEST_ASSERT_EQUAL(proto::SensorStatus::SENSOR_FAULT, imu.status(610));
  ImuManager off(false);
  TEST_ASSERT_EQUAL(proto::SensorStatus::NOT_INSTALLED, off.status(0));
  ImuManager bad(true);
  bad.reportIdentityFailure();
  TEST_ASSERT_EQUAL(proto::SensorStatus::SENSOR_FAULT, bad.status(0));
}

// ---------------------------------------------------------------- IMU защити в ядрото
void test_tilt_protection_emergency_stop() {
  Rig r(imuFeatures());
  r.connectAndArm();
  driveWithImu(r, 80, 80, 300);
  driveWithImu(r, 80, 80, 1500, 0, 40);  // 40° > 35° (филтърът се установява за ~0.5 s)
  TEST_ASSERT_EQUAL(State::EMERGENCY_STOP, r.state());
  TEST_ASSERT_EQUAL_FLOAT(0, r.outL());
  TEST_ASSERT_TRUE(r.sink.hasEvent(SafetyEvent::TILT_STOP));
  TEST_ASSERT_TRUE(r.core->dtcs().entry(proto::Dtc::C0301).latched);
  TEST_ASSERT_TRUE(r.core->dtcs().entry(proto::Dtc::C0301).hasFreeze);
}

void test_rollover_protection_and_arm_refused_when_tilted() {
  Rig r(imuFeatures());
  r.connectAndArm();
  feedImu(r, 0, 0, 100);
  feedImu(r, 170, 0, 30);
  TEST_ASSERT_EQUAL(State::EMERGENCY_STOP, r.state());
  TEST_ASSERT_TRUE(r.sink.hasEvent(SafetyEvent::ROLLOVER));
  TEST_ASSERT_TRUE(r.core->dtcs().isActive(proto::Dtc::C0302));
  r.send(MsgType::CLEAR_FAULT);
  feedImu(r, 170, 0, 30);
  r.arm();  // все още обърната
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::INVALID_STATE), r.sink.lastErrorCode());
  feedImu(r, 0, 0, 3000);  // изправена
  TEST_ASSERT_FALSE(r.core->dtcs().isActive(proto::Dtc::C0302));
  r.arm();
  TEST_ASSERT_EQUAL(State::ARMED, r.state());
}

void test_tilt_protection_can_be_disabled() {
  Rig r(imuFeatures());
  r.connect();
  r.hello();
  r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, 21, 0);
  r.arm();
  driveWithImu(r, 0, 0, 1500, 0, 40);
  TEST_ASSERT_EQUAL(State::ARMED, r.state());
  TEST_ASSERT_TRUE(r.core->dtcs().entry(proto::Dtc::C0301).latched);  // кодът се записва и без защита
}

void test_impact_while_moving_stops() {
  Rig r(imuFeatures());
  r.connect();
  r.hello();
  r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, 1, 100);
  r.arm();
  driveWithImu(r, 100, 100, 600);
  r.core->onImuSample(r.now, rawFromAngles(0, 0, -3.5f));
  r.drive(100, 100);
  r.advance(10);
  TEST_ASSERT_EQUAL(State::EMERGENCY_STOP, r.state());
  TEST_ASSERT_TRUE(r.core->dtcs().entry(proto::Dtc::C0303).latched);
}

void test_imu_lost_while_armed_disarms() {
  Rig r(imuFeatures());
  r.connectAndArm();
  feedImu(r, 0, 0, 100);
  r.driveFor(50, 50, 200);  // без нови IMU проби -> STALE след 200 ms
  r.drive(50, 50);
  r.advance(100);
  TEST_ASSERT_EQUAL(State::CONNECTED, r.state());
  TEST_ASSERT_TRUE(r.sink.hasEvent(SafetyEvent::IMU_LOST));
  TEST_ASSERT_TRUE(r.core->dtcs().isActive(proto::Dtc::C0300));
}

void test_imu_telemetry_frames() {
  Rig r(imuFeatures());
  r.connect();
  r.sink.clear();
  r.advance(150);  // без проби -> N/A
  auto m = r.sink.last(MsgType::IMU_MOTION);
  TEST_ASSERT_NOT_NULL(m);
  TEST_ASSERT_EQUAL_HEX16(0x7FFF, rdU16(&m->bytes[4]));
  feedImu(r, 10, 0, 200);
  auto a = r.sink.last(MsgType::IMU_ATTITUDE);
  TEST_ASSERT_NOT_NULL(a);
  const int16_t roll10 = static_cast<int16_t>(rdU16(&a->bytes[4]));
  TEST_ASSERT_INT_WITHIN(15, 100, roll10);
  TEST_ASSERT_EQUAL(static_cast<int>(proto::SensorStatus::OK), a->bytes[12]);
  TEST_ASSERT_TRUE(r.core->capabilities() & proto::Cap::IMU);
}

void test_imu_calibration_command() {
  Rig r(imuFeatures());
  r.connect();
  r.hello();
  feedImu(r, 0, 0, 50);
  r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, proto::Special::ACTION_CALIBRATE_IMU, 1);
  feedImu(r, 0, 0, 1200);
  TEST_ASSERT_EQUAL(1, r.core->settings().value(39));
  TEST_ASSERT_TRUE(r.core->imu().calibrated());
  Rig n;  // без IMU
  n.connect();
  n.hello();
  n.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, proto::Special::ACTION_CALIBRATE_IMU, 1);
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::UNAVAILABLE), n.sink.lastErrorCode());
}

// ---------------------------------------------------------------- L293D и хардуерно заключване
static MotorPinMap l293dPins() {
  MotorPinMap m;
  m.left = {25, 26, 27, 0, 1};
  m.right = {32, 33, 14, 1, 2};
  m.right.pwmChannelA = 1;
  m.enable = kNoPin;
  m.pwmFrequencyHz = 1000;
  return m;
}

void test_l293d_profile_logic() {
  FakeHal hal;
  L293dDriver d(hal, l293dPins());
  TEST_ASSERT_EQUAL(proto::HwProfile::L293D, d.profile());
  TEST_ASSERT_EQUAL_STRING("L293D", d.name());
  TEST_ASSERT_TRUE(d.begin());
  TEST_ASSERT_EQUAL_FLOAT(0, hal.duty[0]);  // EN1 = LOW
  TEST_ASSERT_EQUAL(1000u, hal.channelFreq[0]);
  d.setEnabled(true);
  d.drive(Side::LEFT, 40, false);
  TEST_ASSERT_TRUE(hal.level[25]);
  TEST_ASSERT_FALSE(hal.level[26]);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.4f, hal.duty[0]);
  d.safeState();
  TEST_ASSERT_EQUAL_FLOAT(0, hal.duty[0]);
  TEST_ASSERT_FALSE(hal.level[25] || hal.level[26]);
  const MotorPinMap pm = l293dPins();
  SensorPins sp;
  sp.servo = 13;
  sp.servoPwmChannel = 6;
  TEST_ASSERT_TRUE(validateHardware(&pm, true, false, sp, false, true, false).ok);
}

void test_hardware_lock_blocks_physical_outputs_and_arm() {
  FakeHal hal;
  L293dDriver raw(hal, l293dPins());
  HardwareLockedDriver locked(raw, true);
  TEST_ASSERT_TRUE(locked.begin());
  locked.setEnabled(true);
  locked.drive(Side::LEFT, 100, false);
  TEST_ASSERT_EQUAL_FLOAT(0, hal.duty[0]);
  TEST_ASSERT_FALSE(locked.enabled());
  // Ядро с физически заключен драйвер: ARM е отказан, приложението не може да го заобиколи.
  FakeSink sink;
  MemorySettingsStore store;
  CoreConfig cfg;
  cfg.profile = proto::HwProfile::L293D;
  cfg.motorsLocked = true;
  SmartDriveCore core(locked, store, sink, &hal, cfg);
  core.begin(0);
  core.onClientConnected(0);
  uint8_t buf[20];
  Command c;
  c.type = static_cast<uint8_t>(MsgType::HELLO);
  c.seq = 1;
  core.onFrame(Channel::SYSTEM, buf, encodeCommand(c, buf, 20), 0);
  c.type = static_cast<uint8_t>(MsgType::ARM);
  c.seq = 2;
  core.onFrame(Channel::SYSTEM, buf, encodeCommand(c, buf, 20), 0);
  TEST_ASSERT_EQUAL(State::CONNECTED, core.state());
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::HARDWARE_LOCKED), sink.lastErrorCode());
  TEST_ASSERT_EQUAL(proto::DriverStatus::LOCKED, core.driverStatus());
  TEST_ASSERT_TRUE(core.hwFlags(0) & proto::HwFlag::MOTORS_LOCKED);
  // Отключен (след валидация): ARM работи и изходите се движат.
  FakeHal hal2;
  L293dDriver raw2(hal2, l293dPins());
  HardwareLockedDriver unlocked(raw2, false);
  unlocked.begin();
  unlocked.setEnabled(true);
  unlocked.drive(Side::LEFT, 50, false);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.5f, hal2.duty[0]);
}

// ---------------------------------------------------------------- ток
static void calibratedCurrent(Rig& r) {
  r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, 16, 2);    // 20A
  r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, 18, 1667);  // нула (mV на извода)
}

static float pinMvForMa(float ma) { return 1667.f + ma / 1000.f * 100.f / 1.5f; }

void test_current_protection_faults_on_sustained_overcurrent() {
  Features f;
  f.current = true;
  Rig r(f);
  r.connect();
  r.hello();
  calibratedCurrent(r);
  r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, 27, 1);  // защита ON
  r.arm();
  for (int i = 0; i < 60; ++i) {
    r.core->onCurrentSampleMv(r.now, pinMvForMa(800));
    r.drive(40, 40);
    r.advance(10);
  }
  TEST_ASSERT_EQUAL(State::DRIVING, r.state());
  for (int i = 0; i < 80; ++i) {
    r.core->onCurrentSampleMv(r.now, pinMvForMa(3000));
    r.drive(40, 40);
    r.advance(10);
  }
  TEST_ASSERT_EQUAL(State::FAULT, r.state());
  TEST_ASSERT_EQUAL(FaultCode::OVERCURRENT, r.core->fault());
  TEST_ASSERT_TRUE(r.core->dtcs().entry(proto::Dtc::P0A02).latched);
  TEST_ASSERT_TRUE(r.core->dtcs().entry(proto::Dtc::P0A03).latched);  // предупреждението е преди това
  TEST_ASSERT_EQUAL_FLOAT(0, r.outL());
  r.send(MsgType::CLEAR_FAULT);  // причината не е постоянна -> изчистваемо
  TEST_ASSERT_EQUAL(State::CONNECTED, r.state());
}

void test_current_warning_without_protection_does_not_stop() {
  Features f;
  f.current = true;
  Rig r(f);
  r.connect();
  r.hello();
  calibratedCurrent(r);
  r.arm();
  for (int i = 0; i < 80; ++i) {
    r.core->onCurrentSampleMv(r.now, pinMvForMa(3000));
    r.drive(40, 40);
    r.advance(10);
  }
  TEST_ASSERT_EQUAL(State::DRIVING, r.state());
  TEST_ASSERT_TRUE(r.core->overcurrentWarning());
  TEST_ASSERT_TRUE(r.core->protectionFlags(r.now) & proto::ProtFlag::OVERCURRENT_WARNING);
}

void test_current_protection_requires_sensor() {
  Rig r;
  r.connect();
  r.hello();
  r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, 27, 1);
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::UNAVAILABLE), r.sink.lastErrorCode());
}

void test_adc_conversion_all_variants() {
  // 1 A през сензора при делител 1.5: 5A=185 mV/A, 20A=100, 30A=66 (на изхода на сензора).
  TEST_ASSERT_FLOAT_WITHIN(2.f, 1000, CurrentSensorManager::computeMa(1667 + 185.f / 1.5f, 1667, 1500, 1));
  TEST_ASSERT_FLOAT_WITHIN(2.f, 1000, CurrentSensorManager::computeMa(1667 + 100.f / 1.5f, 1667, 1500, 2));
  TEST_ASSERT_FLOAT_WITHIN(2.f, 1000, CurrentSensorManager::computeMa(1667 + 66.f / 1.5f, 1667, 1500, 3));
  TEST_ASSERT_FLOAT_WITHIN(2.f, -2000, CurrentSensorManager::computeMa(1667 - 2 * 100.f / 2.0f, 1667, 2000, 2));
  // 5 V изход на ACS712 през делител 1.5 -> 3.33 V на извода (под 3.3 V + толеранс) — затова делителят е задължителен.
  TEST_ASSERT_FLOAT_WITHIN(0.01f, 3.333f, 5.0f / 1.5f);
}

// ---------------------------------------------------------------- DTC / freeze frame
void test_dtc_freeze_frame_get_and_clear() {
  Rig r;
  r.connect();
  r.hello();
  r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, 1, 100);
  r.arm();
  r.driveFor(60, 60, 1000);
  r.send(MsgType::EMERGENCY_STOP, Channel::DRIVE);
  const DtcEntry& e = r.core->dtcs().entry(proto::Dtc::B0400);
  TEST_ASSERT_TRUE(e.latched);
  TEST_ASSERT_TRUE(e.hasFreeze);
  TEST_ASSERT_EQUAL(static_cast<int>(State::DRIVING), e.freeze.state);
  TEST_ASSERT_TRUE(e.freeze.leftOut > 30);
  r.sink.clear();
  r.send(MsgType::GET_DTC);
  TEST_ASSERT_TRUE(r.sink.count(MsgType::DTC_ENTRY) >= 1);
  TEST_ASSERT_TRUE(r.sink.count(MsgType::FREEZE_FRAME) >= 1);
  auto f = r.sink.last(MsgType::FREEZE_FRAME);
  TEST_ASSERT_EQUAL(proto::frameLength(f->type()), f->bytes.size());
  // Изчистване: забранено при ARM, разрешено при DISARMED
  r.send(MsgType::CLEAR_FAULT);
  r.arm();
  r.send(MsgType::CLEAR_DTC);
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::REQUIRES_DISARMED), r.sink.lastErrorCode());
  r.send(MsgType::DISARM);
  r.send(MsgType::CLEAR_DTC);
  TEST_ASSERT_EQUAL(0, r.core->dtcs().count());
  TEST_ASSERT_TRUE(r.sink.hasEvent(SafetyEvent::DTC_CLEARED));
}

void test_watchdog_and_disconnect_record_dtcs() {
  Rig r;
  r.connectAndArm();
  r.driveFor(50, 50, 200);
  r.advance(500);
  TEST_ASSERT_TRUE(r.core->dtcs().entry(proto::Dtc::U0101).latched);
  r.arm();
  r.driveFor(50, 50, 200);
  r.core->onClientDisconnected(r.now);
  TEST_ASSERT_TRUE(r.core->dtcs().entry(proto::Dtc::U0100).latched);
}

// ---------------------------------------------------------------- actuator tests, safe startup, HC-SR04
void test_actuator_tests_locked_by_default() {
  Rig r;
  r.connectAndArm();
  r.send(MsgType::ACTUATOR_TEST, Channel::SYSTEM, 3, 0, 30);
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::HARDWARE_LOCKED), r.sink.lastErrorCode());
  // Дори отключени, импулсът към виртуален (SAFE/SIM) драйвер е отказан.
  Features f;
  f.actuatorTestsUnlocked = true;
  Rig u(f);
  u.connectAndArm();
  u.send(MsgType::ACTUATOR_TEST, Channel::SYSTEM, 3, 0, 30);
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::HARDWARE_LOCKED), u.sink.lastErrorCode());
}

void test_safe_firmware_startup_defaults() {
  VirtualMotorDriver safe(proto::HwProfile::SAFE_NO_MOTORS);
  Rig r(Features{}, &safe);
  TEST_ASSERT_EQUAL(State::DISARMED, r.state());
  const uint8_t hw = r.core->hwFlags(r.now);
  TEST_ASSERT_TRUE(hw & proto::HwFlag::MOTORS_LOCKED);
  TEST_ASSERT_FALSE(hw & proto::HwFlag::IMU_INSTALLED);
  TEST_ASSERT_FALSE(hw & proto::HwFlag::ACTUATOR_TESTS_UNLOCKED);
  TEST_ASSERT_EQUAL(0, r.core->protectionFlags(r.now));
  TEST_ASSERT_EQUAL(proto::DriverStatus::VIRTUAL, r.core->driverStatus());
  TEST_ASSERT_EQUAL(proto::SensorStatus::NOT_INSTALLED, r.core->imu().status(r.now));
  r.connect();
  r.sink.clear();
  r.advance(600);
  auto p = r.sink.last(MsgType::TELEMETRY_POWER);
  TEST_ASSERT_NOT_NULL(p);
  TEST_ASSERT_EQUAL_HEX16(0x7FFF, rdU16(&p->bytes[4]));   // ток N/A
  TEST_ASSERT_EQUAL_HEX16(0xFFFF, rdU16(&p->bytes[9]));   // напрежение N/A
  TEST_ASSERT_EQUAL(0, r.sink.count(MsgType::IMU_MOTION));  // няма IMU -> няма IMU кадри
  TEST_ASSERT_TRUE(r.hal.ops.empty());
}

void test_fixed_ultrasonic_is_forward_even_with_servo() {
  Features f;
  f.ultrasonic = f.servo = true;  // ultrasonicOnServo = false (неподвижен отпред)
  Rig r(f);
  r.connect();
  r.hello();
  r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, 8, 1);
  r.send(MsgType::SET_SERVO_ANGLE, Channel::SYSTEM, 140);
  r.advance(800);
  for (int i = 0; i < 5; ++i) r.core->onUltrasonicSample(r.now, 150);
  TEST_ASSERT_FALSE(r.core->obstacleGate(100, 100, r.now).blocking);
  r.send(MsgType::SENSOR_SCAN, Channel::SYSTEM, 1);  // радар изисква сензор върху сервото
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::UNAVAILABLE), r.sink.lastErrorCode());
}

void test_obstacle_warning_speed_is_configurable() {
  Features f;
  f.ultrasonic = true;
  Rig r(f);
  r.connect();
  r.hello();
  r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, 8, 1);
  r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, 30, 30);
  for (int i = 0; i < 5; ++i) r.core->onUltrasonicSample(r.now, 35);
  auto g = r.core->obstacleGate(100, 100, r.now);
  TEST_ASSERT_TRUE(g.warning);
  TEST_ASSERT_EQUAL(30, g.left);
  // Сензорът е в отказ (timeout) -> fail-safe блокиране напред + DTC C0200
  for (int i = 0; i < 6; ++i) {
    r.core->onUltrasonicSample(r.now, -1);
    r.advance(60);
  }
  TEST_ASSERT_TRUE(r.core->obstacleGate(100, 100, r.now).blocking);
  TEST_ASSERT_TRUE(r.core->dtcs().isActive(proto::Dtc::C0200));
}

void test_settings_cross_validation_v11() {
  Rig r;
  r.connect();
  r.hello();
  r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, 22, 40);  // warn 40 >= stop 35
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::INVALID_COMBINATION), r.sink.lastErrorCode());
  r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, 28, 5000);  // warn >= limit 2000
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::INVALID_COMBINATION), r.sink.lastErrorCode());
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_imu_level_and_angles);
  RUN_TEST(test_imu_complementary_filter_converges_and_yaw_is_relative);
  RUN_TEST(test_imu_tilt_and_rollover_detection);
  RUN_TEST(test_imu_impact_and_harsh_events);
  RUN_TEST(test_imu_calibration_and_motion_rejection);
  RUN_TEST(test_imu_disconnect_and_health);
  RUN_TEST(test_tilt_protection_emergency_stop);
  RUN_TEST(test_rollover_protection_and_arm_refused_when_tilted);
  RUN_TEST(test_tilt_protection_can_be_disabled);
  RUN_TEST(test_impact_while_moving_stops);
  RUN_TEST(test_imu_lost_while_armed_disarms);
  RUN_TEST(test_imu_telemetry_frames);
  RUN_TEST(test_imu_calibration_command);
  RUN_TEST(test_l293d_profile_logic);
  RUN_TEST(test_hardware_lock_blocks_physical_outputs_and_arm);
  RUN_TEST(test_current_protection_faults_on_sustained_overcurrent);
  RUN_TEST(test_current_warning_without_protection_does_not_stop);
  RUN_TEST(test_current_protection_requires_sensor);
  RUN_TEST(test_adc_conversion_all_variants);
  RUN_TEST(test_dtc_freeze_frame_get_and_clear);
  RUN_TEST(test_watchdog_and_disconnect_record_dtcs);
  RUN_TEST(test_actuator_tests_locked_by_default);
  RUN_TEST(test_safe_firmware_startup_defaults);
  RUN_TEST(test_fixed_ultrasonic_is_forward_even_with_servo);
  RUN_TEST(test_obstacle_warning_speed_is_configurable);
  RUN_TEST(test_settings_cross_validation_v11);
  return UNITY_END();
}
