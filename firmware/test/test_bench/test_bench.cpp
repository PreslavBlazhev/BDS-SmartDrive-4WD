// v1.1.1: реален L293D профил (pin map, потвърден от потребителя) и тестов firmware за стенд
// (твърд таван на мощността, кратки импулси, пауза) — заедно с всички аварийни защити.
#include <unity.h>

// Същата комбинация флагове като env esp32_l293d_bench_test (platformio.ini).
#define BDS_PROFILE_L293D
#define BDS_MOTOR_HW_UNLOCK 1
#define BDS_BENCH_TEST 1
#define BDS_ALLOW_ACTUATOR_TESTS 1
#include "../../include/HardwareConfig.h"
#include "../common/TestSupport.h"

using namespace bds;
using namespace testsupport;
using proto::State;

void setUp() {}
void tearDown() {}

// ---------------------------------------------------------------- помощни
struct BenchRig {
  FakeHal hal;
  L293dDriver drv{hal, hw::motorPins()};
  Rig r{Features{}, &drv, false};

  explicit BenchRig(bool bench = true, Features f = Features{}) {
    r.cfg.profile = proto::HwProfile::L293D;
    r.cfg.features = f;
    r.cfg.motorsLocked = false;  // BDS_MOTOR_HW_UNLOCK=1
    if (bench) {
      r.cfg.bench.maxOutputPct = hw::BENCH_MAX_PCT;
      r.cfg.bench.maxPulseMs = hw::BENCH_PULSE_MS;
      r.cfg.bench.cooldownMs = hw::BENCH_COOLDOWN_MS;
    }
    r.rebuild();
  }
  float dutyL() { return hal.duty[0]; }  // EN1 (GPIO27), LEDC канал 0
  float dutyR() { return hal.duty[1]; }  // EN2 (GPIO14), LEDC канал 1
  void setParam(proto::Param p, int16_t v) { r.send(MsgType::SET_CONFIGURATION, Channel::SYSTEM, static_cast<uint8_t>(p), v); }
};

// ---------------------------------------------------------------- GPIO (точно заявените изводи)
void test_l293d_pin_map_matches_user_wiring() {
  const MotorPinMap m = hw::motorPins();
  TEST_ASSERT_EQUAL(25, m.left.a);    // IN1
  TEST_ASSERT_EQUAL(26, m.left.b);    // IN2
  TEST_ASSERT_EQUAL(27, m.left.pwm);  // EN1
  TEST_ASSERT_EQUAL(32, m.right.a);   // IN3
  TEST_ASSERT_EQUAL(33, m.right.b);   // IN4
  TEST_ASSERT_EQUAL(14, m.right.pwm); // EN2
  TEST_ASSERT_EQUAL(kNoPin, m.enable);
  TEST_ASSERT_EQUAL(18, hw::PIN_US_TRIGGER);
  TEST_ASSERT_EQUAL(19, hw::PIN_US_ECHO);
  TEST_ASSERT_EQUAL(34, hw::PIN_CURRENT_ADC);
  TEST_ASSERT_EQUAL(21, hw::PIN_I2C_SDA);
  TEST_ASSERT_EQUAL(22, hw::PIN_I2C_SCL);
  TEST_ASSERT_EQUAL(1000u, m.pwmFrequencyHz);  // L293D е бавен — 1 kHz
}

void test_all_gpio_valid_unique_and_safe() {
  const MotorPinMap m = hw::motorPins();
  const int8_t motor[] = {m.left.a, m.left.b, m.left.pwm, m.right.a, m.right.b, m.right.pwm};
  for (int8_t p : motor) {
    TEST_ASSERT_TRUE_MESSAGE(isValidEsp32Gpio(p), "несъществуващ GPIO");
    TEST_ASSERT_FALSE_MESSAGE(isFlashPin(p), "SPI flash pin");
    TEST_ASSERT_FALSE_MESSAGE(isInputOnlyPin(p), "моторен изход на input-only pin");
    TEST_ASSERT_FALSE_MESSAGE(isStrappingPin(p), "strapping pin за моторен сигнал");
  }
  // всички изводи (мотори + сензори + I2C + LED + серво) са различни
  const int8_t all[] = {m.left.a, m.left.b, m.left.pwm, m.right.a, m.right.b, m.right.pwm, hw::PIN_US_TRIGGER,
                        hw::PIN_US_ECHO, hw::PIN_CURRENT_ADC, hw::PIN_I2C_SDA, hw::PIN_I2C_SCL, hw::PIN_SERVO,
                        hw::PIN_STATUS_LED};
  const size_t n = sizeof(all) / sizeof(all[0]);
  for (size_t i = 0; i < n; ++i)
    for (size_t j = i + 1; j < n; ++j) TEST_ASSERT_NOT_EQUAL_MESSAGE(all[i], all[j], "дублиран GPIO");
  // ACS712 на ADC1 (ADC2 не работи при активен Bluetooth), само вход е позволено
  TEST_ASSERT_TRUE(hw::PIN_CURRENT_ADC >= 32 && hw::PIN_CURRENT_ADC <= 39);
  TEST_ASSERT_FALSE(isStrappingPin(hw::PIN_US_TRIGGER) || isStrappingPin(hw::PIN_US_ECHO));
  TEST_ASSERT_FALSE(isStrappingPin(hw::PIN_I2C_SDA) || isStrappingPin(hw::PIN_I2C_SCL));
  // Пълната валидация (както на ESP32 при boot) — с и без сензорите
  TEST_ASSERT_TRUE(validateHardware(&m, true, false, hw::sensorPins(), false, false, false).ok);
  TEST_ASSERT_TRUE(validateHardware(&m, true, false, hw::sensorPins(), true, false, true).ok);
  // Всички моторни изводи са в списъка, който SAFE профилът държи в LOW
  for (int8_t p : motor) {
    bool reserved = false;
    for (int8_t q : hw::MOTOR_RESERVED_PINS) reserved |= q == p;
    TEST_ASSERT_TRUE(reserved);
  }
}

void test_bench_build_flags() {
  TEST_ASSERT_TRUE(hw::MOTORS_PHYSICAL);
  TEST_ASSERT_FALSE(hw::MOTORS_LOCKED);
  TEST_ASSERT_TRUE(hw::BENCH_TEST);
  TEST_ASSERT_EQUAL(40, hw::BENCH_MAX_PCT);
  TEST_ASSERT_EQUAL(500, hw::BENCH_PULSE_MS);
  TEST_ASSERT_EQUAL(1500, hw::BENCH_COOLDOWN_MS);
  // непроверените сензори са изключени
  TEST_ASSERT_FALSE(hw::FEATURE_ULTRASONIC);
  TEST_ASSERT_FALSE(hw::FEATURE_CURRENT);
  TEST_ASSERT_FALSE(hw::FEATURE_IMU);
  TEST_ASSERT_FALSE(hw::FEATURE_SERVO);
}

// ---------------------------------------------------------------- старт
void test_bench_boots_disarmed_with_outputs_low() {
  BenchRig b;
  TEST_ASSERT_EQUAL(State::DISARMED, b.r.state());
  TEST_ASSERT_EQUAL_FLOAT(0, b.dutyL());
  TEST_ASSERT_EQUAL_FLOAT(0, b.dutyR());
  TEST_ASSERT_FALSE(b.hal.level[25] || b.hal.level[26] || b.hal.level[32] || b.hal.level[33]);
  // DRIVE без ARM е отказан
  b.r.connect();
  b.r.hello();
  b.r.drive(100, 100);
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::NOT_ARMED), b.r.sink.lastErrorCode());
  b.r.advance(100);
  TEST_ASSERT_EQUAL_FLOAT(0, b.dutyL());
}

// ---------------------------------------------------------------- ограничена мощност
void test_bench_hard_cap_cannot_be_raised_from_app() {
  BenchRig b;
  b.r.connect();
  b.r.hello();
  b.setParam(proto::Param::MAX_SPEED, 100);
  b.setParam(proto::Param::MIN_EFFECTIVE, 60);
  b.setParam(proto::Param::ACCEL_RATE, 1000);
  b.r.arm();
  TEST_ASSERT_EQUAL(State::ARMED, b.r.state());
  float peakL = 0, peakR = 0;
  for (int t = 0; t < 400; t += 10) {
    if (t % 50 == 0) b.r.drive(100, -100);
    b.r.advance(10);
    if (b.dutyL() > peakL) peakL = b.dutyL();
    if (b.dutyR() > peakR) peakR = b.dutyR();
    TEST_ASSERT_TRUE(b.r.core->motors().applied(Side::LEFT) <= 40.001f);
    TEST_ASSERT_TRUE(b.r.core->motors().applied(Side::RIGHT) >= -40.001f);
  }
  TEST_ASSERT_FLOAT_WITHIN(0.005f, 0.40f, peakL);  // достига тавана, но не го надвишава
  TEST_ASSERT_FLOAT_WITHIN(0.005f, 0.40f, peakR);
  TEST_ASSERT_TRUE(b.hal.level[25] && !b.hal.level[26]);  // ляво напред
  TEST_ASSERT_TRUE(!b.hal.level[32] && b.hal.level[33]);  // дясно назад
}

// ---------------------------------------------------------------- кратки импулси
void test_bench_pulse_is_cut_after_limit() {
  BenchRig b;
  b.r.connectAndArm();
  uint32_t cutAt = 0;
  const uint32_t start = b.r.now;
  for (int t = 0; t < 1200; t += 10) {
    if (t % 50 == 0) b.r.drive(60, 60);
    b.r.advance(10);
    if (!cutAt && b.r.state() == State::STOPPED) cutAt = b.r.now;
  }
  TEST_ASSERT_NOT_EQUAL(0u, cutAt);
  TEST_ASSERT_TRUE(cutAt - start <= hw::BENCH_PULSE_MS + 30);
  TEST_ASSERT_EQUAL(1u, b.r.core->benchCutCount());
  TEST_ASSERT_EQUAL(State::STOPPED, b.r.state());
  TEST_ASSERT_EQUAL_FLOAT(0, b.dutyL());  // моторите са спрели въпреки задържания джойстик
  TEST_ASSERT_EQUAL_FLOAT(0, b.dutyR());
  TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::NEUTRAL_REQUIRED), b.r.sink.lastErrorCode());
  TEST_ASSERT_TRUE(b.r.sink.hasEvent(SafetyEvent::STOP_REQUESTED));
}

void test_bench_requires_neutral_and_cooldown_before_next_pulse() {
  BenchRig b;
  b.r.connectAndArm();
  b.r.driveFor(50, 50, 700);
  TEST_ASSERT_EQUAL(State::STOPPED, b.r.state());
  // веднага 0/0 -> все още STOPPED (пауза)
  b.r.driveFor(0, 0, 500);
  TEST_ASSERT_EQUAL(State::STOPPED, b.r.state());
  // след паузата 0/0 -> ARMED, нов импулс е разрешен
  b.r.driveFor(0, 0, hw::BENCH_COOLDOWN_MS);
  TEST_ASSERT_EQUAL(State::ARMED, b.r.state());
  b.r.driveFor(50, 50, 200);
  TEST_ASSERT_EQUAL(State::DRIVING, b.r.state());
  TEST_ASSERT_TRUE(b.dutyL() > 0.f);
}

void test_short_pulses_within_limit_are_not_cut() {
  BenchRig b;
  b.r.connectAndArm();
  for (int i = 0; i < 3; ++i) {
    b.r.driveFor(40, 40, 300);
    b.r.driveFor(0, 0, 400);
  }
  TEST_ASSERT_EQUAL(0u, b.r.core->benchCutCount());
  TEST_ASSERT_NOT_EQUAL(State::STOPPED, b.r.state());
}

void test_no_limits_without_bench_flag() {
  BenchRig b(false);
  b.r.connect();
  b.r.hello();
  b.setParam(proto::Param::MAX_SPEED, 100);
  b.r.arm();
  b.r.driveFor(100, 100, 2000);
  TEST_ASSERT_EQUAL(State::DRIVING, b.r.state());
  TEST_ASSERT_EQUAL(0u, b.r.core->benchCutCount());
  TEST_ASSERT_FLOAT_WITHIN(0.005f, 1.0f, b.dutyL());
}

// ---------------------------------------------------------------- защитите остават
void test_bench_estop_watchdog_disconnect_still_work() {
  {  // E-STOP по време на импулс
    BenchRig b;
    b.r.connectAndArm();
    b.r.driveFor(40, 40, 200);
    b.r.send(MsgType::EMERGENCY_STOP);
    b.r.advance(10);
    TEST_ASSERT_EQUAL(State::EMERGENCY_STOP, b.r.state());
    TEST_ASSERT_EQUAL_FLOAT(0, b.dutyL());
    b.r.drive(40, 40);
    TEST_ASSERT_EQUAL(static_cast<int>(ErrorCode::ESTOP_LATCHED), b.r.sink.lastErrorCode());
  }
  {  // watchdog: командите спират
    BenchRig b;
    b.r.connectAndArm();
    b.r.driveFor(40, 40, 100);
    b.r.advance(400);
    TEST_ASSERT_EQUAL(State::CONNECTED, b.r.state());
    TEST_ASSERT_EQUAL_FLOAT(0, b.dutyL());
    TEST_ASSERT_EQUAL(1u, b.r.core->diagnostics().watchdogTrips);
  }
  {  // загуба на връзката
    BenchRig b;
    b.r.connectAndArm();
    b.r.driveFor(40, 40, 100);
    b.r.core->onClientDisconnected(b.r.now);
    b.r.advance(20);
    TEST_ASSERT_EQUAL_FLOAT(0, b.dutyL());
    TEST_ASSERT_FALSE(b.r.core->motors().isEnabled());
  }
  {  // DISARM
    BenchRig b;
    b.r.connectAndArm();
    b.r.driveFor(40, 40, 100);
    b.r.send(MsgType::DISARM);
    b.r.advance(10);
    TEST_ASSERT_EQUAL(State::CONNECTED, b.r.state());
    TEST_ASSERT_EQUAL_FLOAT(0, b.dutyL());
  }
}

void test_bench_actuator_pulse_one_side_capped_and_short() {
  Features f;
  f.actuatorTestsUnlocked = true;
  BenchRig b(true, f);
  b.r.connectAndArm();
  b.r.send(MsgType::ACTUATOR_TEST, Channel::SYSTEM, static_cast<uint8_t>(proto::ActuatorTest::LEFT_PULSE), 0, 100);
  TEST_ASSERT_TRUE(b.r.sink.hasEvent(SafetyEvent::ACTUATOR_TEST));
  float peak = 0;
  for (int t = 0; t < 300; t += 10) {
    if (t % 50 == 0) b.r.drive(0, 0);  // приложението държи неутрално управление (watchdog)
    b.r.advance(10);
    if (b.dutyL() > peak) peak = b.dutyL();
    TEST_ASSERT_EQUAL_FLOAT(0, b.dutyR());  // само лявата страна
  }
  TEST_ASSERT_TRUE(peak > 0.f && peak <= 0.30f + 0.001f);  // импулсът е ≤ 30%
  b.r.advance(600);
  TEST_ASSERT_EQUAL_FLOAT(0, b.dutyL());  // приключил
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_l293d_pin_map_matches_user_wiring);
  RUN_TEST(test_all_gpio_valid_unique_and_safe);
  RUN_TEST(test_bench_build_flags);
  RUN_TEST(test_bench_boots_disarmed_with_outputs_low);
  RUN_TEST(test_bench_hard_cap_cannot_be_raised_from_app);
  RUN_TEST(test_bench_pulse_is_cut_after_limit);
  RUN_TEST(test_bench_requires_neutral_and_cooldown_before_next_pulse);
  RUN_TEST(test_short_pulses_within_limit_are_not_cut);
  RUN_TEST(test_no_limits_without_bench_flag);
  RUN_TEST(test_bench_estop_watchdog_disconnect_still_work);
  RUN_TEST(test_bench_actuator_pulse_one_side_capped_and_short);
  return UNITY_END();
}
