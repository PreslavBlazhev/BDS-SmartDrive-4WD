// Драйвер-специфична логика на изводите, рампи, trim, инверсия, минимална скорост, сензорна математика.
#include <unity.h>

#include "../common/TestSupport.h"

using namespace bds;
using namespace testsupport;

void setUp() {}
void tearDown() {}

static MotorPinMap tbPins() {
  MotorPinMap m;
  m.left = {25, 26, 27, 0, 1};
  m.right = {32, 33, 14, 1, 2};
  m.right.pwmChannelA = 1;
  m.enable = 23;
  return m;
}

void test_tb6612_boot_is_safe_and_directions() {
  FakeHal hal;
  Tb6612Driver d(hal, tbPins());
  TEST_ASSERT_TRUE(d.begin());
  TEST_ASSERT_FALSE(hal.level[23]);  // STBY = LOW
  TEST_ASSERT_EQUAL_FLOAT(0, hal.duty[0]);
  d.drive(Side::LEFT, 50, false);  // не е разрешен -> 0
  TEST_ASSERT_EQUAL_FLOAT(0, hal.duty[0]);
  d.setEnabled(true);
  TEST_ASSERT_TRUE(hal.level[23]);
  d.drive(Side::LEFT, 50, false);
  TEST_ASSERT_TRUE(hal.level[25]);
  TEST_ASSERT_FALSE(hal.level[26]);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.5f, hal.duty[0]);
  d.drive(Side::LEFT, -30, false);
  TEST_ASSERT_FALSE(hal.level[25]);
  TEST_ASSERT_TRUE(hal.level[26]);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.3f, hal.duty[0]);
  d.drive(Side::LEFT, 0, true);  // short brake
  TEST_ASSERT_TRUE(hal.level[25] && hal.level[26]);
  d.drive(Side::LEFT, 0, false);  // coast
  TEST_ASSERT_FALSE(hal.level[25] || hal.level[26]);
  d.drive(Side::RIGHT, 100, false);
  d.safeState();
  TEST_ASSERT_FALSE(hal.level[23]);
  TEST_ASSERT_EQUAL_FLOAT(0, hal.duty[1]);
  TEST_ASSERT_FALSE(d.enabled());
}

void test_drv8833_pwm_on_inputs() {
  FakeHal hal;
  MotorPinMap m;
  m.left = {25, 26, kNoPin, 0, 1};
  m.right = {32, 33, kNoPin, 2, 3};
  m.enable = 23;
  Drv8833Driver d(hal, m);
  TEST_ASSERT_TRUE(d.begin());
  TEST_ASSERT_EQUAL(25, hal.channelPin[0]);
  TEST_ASSERT_EQUAL(26, hal.channelPin[1]);
  d.setEnabled(true);
  d.drive(Side::LEFT, 40, false);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.4f, hal.duty[0]);
  TEST_ASSERT_EQUAL_FLOAT(0, hal.duty[1]);
  d.drive(Side::LEFT, -40, false);
  TEST_ASSERT_EQUAL_FLOAT(0, hal.duty[0]);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.4f, hal.duty[1]);
  d.drive(Side::LEFT, 0, true);
  TEST_ASSERT_EQUAL_FLOAT(1, hal.duty[0]);
  TEST_ASSERT_EQUAL_FLOAT(1, hal.duty[1]);
  d.safeState();
  TEST_ASSERT_EQUAL_FLOAT(0, hal.duty[0]);
  TEST_ASSERT_EQUAL_FLOAT(0, hal.duty[1]);
  TEST_ASSERT_FALSE(hal.level[23]);
}

void test_l298n_enable_low_is_safe_state() {
  FakeHal hal;
  MotorPinMap m = tbPins();
  m.enable = kNoPin;
  m.pwmFrequencyHz = 1000;
  L298nDriver d(hal, m);
  TEST_ASSERT_TRUE(d.begin());
  TEST_ASSERT_EQUAL(1000u, hal.channelFreq[0]);
  d.setEnabled(true);
  d.drive(Side::RIGHT, 70, false);
  TEST_ASSERT_TRUE(hal.level[32]);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.7f, hal.duty[1]);
  d.drive(Side::RIGHT, 0, false);
  TEST_ASSERT_EQUAL_FLOAT(0, hal.duty[1]);  // EN=L -> свободно въртене
  d.drive(Side::RIGHT, 0, true);
  TEST_ASSERT_EQUAL_FLOAT(1, hal.duty[1]);
  TEST_ASSERT_EQUAL(hal.level[32], hal.level[33]);  // IN1=IN2 -> спиране
  d.safeState();
  TEST_ASSERT_EQUAL_FLOAT(0, hal.duty[1]);
}

void test_driver_unavailable_when_pwm_setup_fails() {
  FakeHal hal;
  hal.failPwm = true;
  Tb6612Driver d(hal, tbPins());
  TEST_ASSERT_FALSE(d.begin());
  TEST_ASSERT_FALSE(d.available());
}

void test_max_speed_and_trim() {
  TEST_ASSERT_EQUAL_FLOAT(60, MotorController::applyMaxAndTrim(100, Side::LEFT, 60, 0));
  TEST_ASSERT_EQUAL_FLOAT(-30, MotorController::applyMaxAndTrim(-50, Side::RIGHT, 60, 0));
  TEST_ASSERT_EQUAL_FLOAT(90, MotorController::applyMaxAndTrim(100, Side::RIGHT, 100, 10));   // trim>0 -> дясна -10%
  TEST_ASSERT_EQUAL_FLOAT(100, MotorController::applyMaxAndTrim(100, Side::LEFT, 100, 10));
  TEST_ASSERT_EQUAL_FLOAT(85, MotorController::applyMaxAndTrim(100, Side::LEFT, 100, -15));   // trim<0 -> лява -15%
  TEST_ASSERT_EQUAL_FLOAT(100, MotorController::applyMaxAndTrim(127, Side::LEFT, 100, 0));    // ограничаване
}

void test_min_effective_speed() {
  TEST_ASSERT_EQUAL_FLOAT(0, MotorController::applyMinEffective(0, 30));
  TEST_ASSERT_EQUAL_FLOAT(65, MotorController::applyMinEffective(50, 30));
  TEST_ASSERT_EQUAL_FLOAT(-100, MotorController::applyMinEffective(-100, 30));
  TEST_ASSERT_EQUAL_FLOAT(30.7f, MotorController::applyMinEffective(1, 30));
}

void test_inversion_applied_to_driver_only() {
  VirtualMotorDriver v(proto::HwProfile::SIMULATION);
  MotorController mc(v);
  SettingsManager sm(*new MemorySettingsStore());
  sm.set(static_cast<uint8_t>(proto::Param::INVERT_LEFT), 1);
  sm.set(static_cast<uint8_t>(proto::Param::MAX_SPEED), 100);
  mc.configure(sm.get());
  mc.enable();
  mc.setTargets(100, 100, false);
  for (uint32_t t = 0; t <= 2000; t += 10) mc.update(t);
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 100, mc.output(Side::LEFT));      // логически: напред
  TEST_ASSERT_FLOAT_WITHIN(0.1f, -100, v.lastPercent(Side::LEFT));  // физически: обърнат
  TEST_ASSERT_FLOAT_WITHIN(0.1f, 100, v.lastPercent(Side::RIGHT));
}

void test_deceleration_rate() {
  VirtualMotorDriver v(proto::HwProfile::SIMULATION);
  MotorController mc(v);
  MemorySettingsStore st;
  SettingsManager sm(st);
  sm.set(static_cast<uint8_t>(proto::Param::MAX_SPEED), 100);
  mc.configure(sm.get());  // DECEL 300 %/s
  mc.enable();
  mc.setTargets(100, 100, false);
  uint32_t t = 0;
  for (; t <= 1000; t += 10) mc.update(t);
  t = 1000;
  mc.stopSmooth();
  for (int i = 0; i < 10; ++i) mc.update(t += 10);  // 100 ms
  TEST_ASSERT_FLOAT_WITHIN(1.0f, 70, mc.output(Side::LEFT));
  for (int i = 0; i < 40; ++i) mc.update(t += 10);
  TEST_ASSERT_EQUAL_FLOAT(0, mc.output(Side::LEFT));
}

void test_current_sensor_math_and_calibration() {
  // 20A вариант, делител 1.5: 100 mV/A на сензора -> 66.7 mV/A на извода.
  TEST_ASSERT_FLOAT_WITHIN(1.0f, 1000, CurrentSensorManager::computeMa(1733.3f, 1666.6f, 1500, 2));
  TEST_ASSERT_FLOAT_WITHIN(1.0f, -1000, CurrentSensorManager::computeMa(1599.9f, 1666.6f, 1500, 2));
  TEST_ASSERT_EQUAL_FLOAT(0, CurrentSensorManager::computeMa(2000, 1666, 1500, 0));  // неизвестен вариант
  CurrentSensorManager c(true);
  MemorySettingsStore st;
  SettingsManager sm(st);
  c.configure(sm.get());
  c.addSampleMv(0, 1650);
  TEST_ASSERT_EQUAL(proto::SensorStatus::NOT_CALIBRATED, c.status(0));
  TEST_ASSERT_EQUAL(0x7FFF, c.currentMa(0));  // N/A, не измислена стойност
  c.beginZeroCalibration(0);
  for (uint32_t t = 10; t <= 600; t += 10) c.addSampleMv(t, 1650);
  int16_t z = 0;
  TEST_ASSERT_TRUE(c.pollZeroCalibration(600, z));
  TEST_ASSERT_INT_WITHIN(2, 1650, z);
}

void test_disabled_current_sensor_reports_disabled() {
  CurrentSensorManager c(false);
  c.addSampleMv(0, 1650);
  TEST_ASSERT_EQUAL(proto::SensorStatus::NOT_INSTALLED, c.status(0));
}

void test_servo_limits_and_pulse() {
  FakeHal hal;
  ServoController s(&hal, true, 13, 6);
  MemorySettingsStore st;
  SettingsManager sm(st);
  TEST_ASSERT_TRUE(s.begin(sm.get()));
  TEST_ASSERT_EQUAL(50u, hal.channelFreq[6]);
  TEST_ASSERT_FALSE(s.setAngle(10));   // под минимума 30°
  TEST_ASSERT_FALSE(s.setAngle(170));  // над максимума 150°
  TEST_ASSERT_TRUE(s.setAngle(120));
  TEST_ASSERT_EQUAL(1500, s.pulseForAngle(90));
  TEST_ASSERT_EQUAL(1000, s.pulseForAngle(0));
  for (uint32_t t = 0; t <= 1000; t += 20) s.update(t, false);
  TEST_ASSERT_EQUAL(120, s.angle());
  TEST_ASSERT_FLOAT_WITHIN(0.001f, s.pulseForAngle(120) / 20000.f, hal.duty[6]);
}

void test_grouped_four_channel_driver() {
  FakeHal hal;
  MotorPinMap front = tbPins();
  MotorPinMap rear;
  rear.left = {4, 16, 17, 2, 3};
  rear.left.pwmChannelA = 2;
  rear.right = {21, 22, 15, 3, 3};
  rear.right.pwmChannelA = 3;
  rear.enable = 5;
  Tb6612Driver f(hal, front), r(hal, rear);
  GroupedMotorDriver g(f, r);
  TEST_ASSERT_TRUE(g.begin());
  g.setEnabled(true);
  g.drive(Side::LEFT, 40, false);
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.4f, hal.duty[0]);  // преден ляв
  TEST_ASSERT_FLOAT_WITHIN(0.001f, 0.4f, hal.duty[2]);  // заден ляв
  TEST_ASSERT_TRUE(hal.level[4]);
  g.safeState();
  TEST_ASSERT_FALSE(hal.level[23]);
  TEST_ASSERT_FALSE(hal.level[5]);
  TEST_ASSERT_EQUAL_FLOAT(0, hal.duty[2]);
}

void test_median_filter() {
  float a[] = {5, 1, 3};
  TEST_ASSERT_EQUAL_FLOAT(3, UltrasonicManager::medianOf(a, 3));
  float b[] = {10, 200, 11, 12, 9};
  TEST_ASSERT_EQUAL_FLOAT(11, UltrasonicManager::medianOf(b, 5));
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_tb6612_boot_is_safe_and_directions);
  RUN_TEST(test_drv8833_pwm_on_inputs);
  RUN_TEST(test_l298n_enable_low_is_safe_state);
  RUN_TEST(test_driver_unavailable_when_pwm_setup_fails);
  RUN_TEST(test_max_speed_and_trim);
  RUN_TEST(test_min_effective_speed);
  RUN_TEST(test_inversion_applied_to_driver_only);
  RUN_TEST(test_deceleration_rate);
  RUN_TEST(test_current_sensor_math_and_calibration);
  RUN_TEST(test_disabled_current_sensor_reports_disabled);
  RUN_TEST(test_servo_limits_and_pulse);
  RUN_TEST(test_grouped_four_channel_driver);
  RUN_TEST(test_median_filter);
  return UNITY_END();
}
