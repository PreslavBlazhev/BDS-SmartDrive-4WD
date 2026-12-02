// ============================================================================
// BDS SmartDrive 4WD — ЦЕНТРАЛНА ХАРДУЕРНА КОНФИГУРАЦИЯ (единственото място с номера на GPIO)
// ============================================================================
//
// СТАТУС: PIN MAP ПОТВЪРДЕН ОТ ПОТРЕБИТЕЛЯ (30.11.2026) за L293D:
//   IN1=25 IN2=26 EN1=27 IN3=32 IN4=33 EN2=14, HC-SR04 TRIG=18 ECHO=19, ACS712=34, MPU6050 SDA=21 SCL=22.
//   Свързването с мултиметър все още НЕ е проверено (docs/21).
// Всяка промяна документирайте в hardware/configurations/PIN_MAP_CHANGELOG.md
//
// Профилът се избира от platformio.ini (build_flags -DBDS_PROFILE_...).
// По подразбиране: BDS_PROFILE_SAFE_NO_MOTORS — моторните изводи НЕ се конфигурират изобщо.
//
// Защо тези изводи (класически ESP32-WROOM-32, DevKit 38 pin):
//   GPIO25/26/27/32/33/14 — обикновени I/O, не са strapping pins, не са flash pins.
//     (GPIO14 може да подаде кратки импулси при boot — затова STBY/nSLEEP се държи LOW с pull-down.)
//   GPIO23 — STBY/nSLEEP. НУЖЕН Е ВЪНШЕН PULL-DOWN 10 kΩ към GND, за да е изключен драйверът,
//            докато ESP32 се рестартира или е без програма.
//   GPIO18/19 — HC-SR04. Echo (5 V) МИНАВА ПРЕЗ ДЕЛИТЕЛ НА НАПРЕЖЕНИЕ преди GPIO19!
//   GPIO13 — SG90 сигнал. Захранването на сервото е ОТДЕЛНО 5 V, не от 3V3 извода.
//   GPIO34 — ACS712 (ADC1, само вход). Изходът на ACS712 (до 5 V) минава през делител!
//   ЗАБРАНЕНИ: GPIO6..11 (SPI flash). GPIO34..39 — само входове.
//   ИЗБЯГВАНИ: GPIO0, 2, 5, 12, 15 (strapping pins) за моторни сигнали.
//
// LEDC (PWM) разпределение — каналите 2k и 2k+1 делят един таймер:
//   канали 0..3 -> мотори (таймери 0 и 1, 20 kHz или 1 kHz за L298N)
//   канал 6     -> серво (таймер 3, 50 Hz) — няма конфликт с моторите.
// ============================================================================
#pragma once

#include "MotorDriver.h"
#include "HardwareValidation.h"
#include "ProtocolDefs.h"

// ---------------------------------------------------------------- избор на профил
#if (defined(BDS_PROFILE_SIMULATION) + defined(BDS_PROFILE_SAFE_NO_MOTORS) + defined(BDS_PROFILE_TB6612FNG) + \
     defined(BDS_PROFILE_DRV8833) + defined(BDS_PROFILE_L298N) + defined(BDS_PROFILE_CUSTOM_DRIVER) + defined(BDS_PROFILE_L293D)) > 1
#error "Изберете САМО ЕДИН хардуерен профил"
#endif
#if !defined(BDS_PROFILE_SIMULATION) && !defined(BDS_PROFILE_TB6612FNG) && !defined(BDS_PROFILE_DRV8833) && \
    !defined(BDS_PROFILE_L298N) && !defined(BDS_PROFILE_CUSTOM_DRIVER) && !defined(BDS_PROFILE_SAFE_NO_MOTORS) && !defined(BDS_PROFILE_L293D)
#define BDS_PROFILE_SAFE_NO_MOTORS
#endif

// ---------------------------------------------------------------- опционални модули
// Включвайте ги ЕДВА след проверено свързване (docs/05_WIRING_GUIDE_BG.md, docs/14_HARDWARE_VALIDATION_BG.md).
#ifndef BDS_ENABLE_ULTRASONIC
#define BDS_ENABLE_ULTRASONIC 0
#endif
#ifndef BDS_ENABLE_SERVO
#define BDS_ENABLE_SERVO 0
#endif
#ifndef BDS_ENABLE_CURRENT_SENSOR
#define BDS_ENABLE_CURRENT_SENSOR 0
#endif

#ifndef BDS_ENABLE_IMU
#define BDS_ENABLE_IMU 0  // MPU6050 — изключен, докато пиновете не бъдат запоени и връзката проверена
#endif
#ifndef BDS_ULTRASONIC_ON_SERVO
#define BDS_ULTRASONIC_ON_SERVO 0  // HC-SR04 е монтиран НЕПОДВИЖНО отпред
#endif
// Физическите мотори са ХАРДУЕРНО ЗАКЛЮЧЕНИ, докато не се компилира с -DBDS_MOTOR_HW_UNLOCK=1.
#ifndef BDS_MOTOR_HW_UNLOCK
#define BDS_MOTOR_HW_UNLOCK 0
#endif
#ifndef BDS_ALLOW_ACTUATOR_TESTS
#define BDS_ALLOW_ACTUATOR_TESTS 0
#endif

// ТЕСТОВ firmware за стенд (env esp32_l293d_bench_test): твърд таван на мощността и кратки импулси.
// Не е за каране по земя. Стойностите не могат да се надвишат от приложението.
// Размяна на ляв/десен моторен канал в софтуера (когато моторите са физически разменени).
#ifndef BDS_SWAP_SIDES
#define BDS_SWAP_SIDES 0
#endif
#ifndef BDS_BENCH_TEST
#define BDS_BENCH_TEST 0
#endif
#ifndef BDS_BENCH_MAX_PCT
#define BDS_BENCH_MAX_PCT 40      // максимален PWM към драйвера, %
#endif
#ifndef BDS_BENCH_PULSE_MS
#define BDS_BENCH_PULSE_MS 500    // максимална продължителност на един импулс
#endif
#ifndef BDS_BENCH_COOLDOWN_MS
#define BDS_BENCH_COOLDOWN_MS 1500  // пауза между импулсите (охлаждане на L293D)
#endif
#if BDS_BENCH_TEST
#if BDS_BENCH_MAX_PCT < 1 || BDS_BENCH_MAX_PCT > 60
#error "BDS_BENCH_MAX_PCT трябва да е 1..60 в тестовия firmware"
#endif
#if BDS_BENCH_PULSE_MS < 50 || BDS_BENCH_PULSE_MS > 2000
#error "BDS_BENCH_PULSE_MS трябва да е 50..2000 ms"
#endif
#if BDS_ENABLE_ULTRASONIC || BDS_ENABLE_CURRENT_SENSOR || BDS_ENABLE_IMU || BDS_ENABLE_SERVO
#error "Тестовият firmware НЕ включва непроверени сензори (HC-SR04/ACS712/MPU6050/SG90)"
#endif
#endif

// BLE сигурност: 0 = без сдвояване (за първо пускане), 2 = сдвояване с 6-цифрен код + криптиране.
#ifndef BDS_BLE_SECURITY
#define BDS_BLE_SECURITY 0
#endif
#ifndef BDS_BLE_PASSKEY
#define BDS_BLE_PASSKEY 246810  // СМЕНЕТЕ преди демонстрация, ако включите BDS_BLE_SECURITY=2
#endif

namespace hw {

// ---------------------------------------------------------------- сензори (всички профили)
constexpr int8_t PIN_US_TRIGGER = 18;
constexpr int8_t PIN_US_ECHO = 19;     // ВНИМАНИЕ: през делител 5 V -> 3.3 V
constexpr int8_t PIN_SERVO = 13;
constexpr uint8_t SERVO_PWM_CHANNEL = 6;
constexpr int8_t PIN_CURRENT_ADC = 34;  // ВНИМАНИЕ: през делител, ако ACS712 е захранен с 5 V
constexpr int8_t PIN_STATUS_LED = 2;    // вграден LED на повечето DevKit платки (само индикация)
constexpr int8_t PIN_I2C_SDA = 21;      // MPU6050 SDA (свободен в ЗАДАДЕНИЯ pin map — проверено)
constexpr int8_t PIN_I2C_SCL = 22;      // MPU6050 SCL
constexpr uint8_t MPU6050_ADDR = 0x68;  // AD0 = GND (0x69 при AD0 = 3.3 V)

// Изводи, резервирани за моторния драйвер. В SAFE профила се ДЪРЖАТ активно в LOW,
// така че дори свързан драйвер (L293D EN1/EN2, TB6612 STBY…) остава забранен.
constexpr int8_t MOTOR_RESERVED_PINS[] = {25, 26, 27, 32, 33, 14, 23};

inline bds::SensorPins sensorPins() {
  bds::SensorPins s;
  s.usTrigger = PIN_US_TRIGGER;
  s.usEcho = PIN_US_ECHO;
  s.servo = PIN_SERVO;
  s.servoPwmChannel = SERVO_PWM_CHANNEL;
  s.currentAdc = PIN_CURRENT_ADC;
  return s;
}

// ---------------------------------------------------------------- профили
#if defined(BDS_PROFILE_SIMULATION)
constexpr bds::proto::HwProfile PROFILE = bds::proto::HwProfile::SIMULATION;
constexpr bool MOTORS_PHYSICAL = false;
constexpr bool FEATURE_ULTRASONIC = true;  // симулиран
constexpr bool FEATURE_SERVO = true;       // симулиран (без PWM)
constexpr bool FEATURE_CURRENT = true;     // симулиран
constexpr bool FEATURE_IMU = true;         // симулиран
constexpr bool SENSORS_SIMULATED = true;

#elif defined(BDS_PROFILE_SAFE_NO_MOTORS)
constexpr bds::proto::HwProfile PROFILE = bds::proto::HwProfile::SAFE_NO_MOTORS;
constexpr bool MOTORS_PHYSICAL = false;
constexpr bool FEATURE_ULTRASONIC = BDS_ENABLE_ULTRASONIC;
constexpr bool FEATURE_SERVO = BDS_ENABLE_SERVO;
constexpr bool FEATURE_CURRENT = BDS_ENABLE_CURRENT_SENSOR;
constexpr bool FEATURE_IMU = BDS_ENABLE_IMU;
constexpr bool SENSORS_SIMULATED = false;

#elif defined(BDS_PROFILE_TB6612FNG)
// TB6612FNG: VM = захранване на моторите (до 13.5 V), VCC = 3.3 V логика от ESP32.
//   Канал A = ЛЯВА страна, канал B = ДЯСНА страна. 1.2 A продължително / 3.2 A пик на канал.
constexpr bds::proto::HwProfile PROFILE = bds::proto::HwProfile::TB6612FNG;
constexpr bool MOTORS_PHYSICAL = true;
inline bds::MotorPinMap motorPins() {
  bds::MotorPinMap m;
  m.left.a = 25;    // AIN1
  m.left.b = 26;    // AIN2
  m.left.pwm = 27;  // PWMA
  m.left.pwmChannelA = 0;
  m.right.a = 32;    // BIN1
  m.right.b = 33;    // BIN2
  m.right.pwm = 14;  // PWMB
  m.right.pwmChannelA = 1;
  m.enable = 23;  // STBY (+ външен 10 kΩ pull-down)
  m.enableActiveHigh = true;
  m.pwmFrequencyHz = 20000;
  m.pwmResolutionBits = 10;
  m.directionChangeDelayMs = 100;
  return m;
}

#elif defined(BDS_PROFILE_DRV8833)
// DRV8833: PWM директно върху IN1/IN2. VM 2.7..10.8 V. ~1.5 A RMS на канал (зависи от модула и охлаждането).
constexpr bds::proto::HwProfile PROFILE = bds::proto::HwProfile::DRV8833;
constexpr bool MOTORS_PHYSICAL = true;
inline bds::MotorPinMap motorPins() {
  bds::MotorPinMap m;
  m.left.a = 25;  // AIN1 (PWM)
  m.left.b = 26;  // AIN2 (PWM)
  m.left.pwmChannelA = 0;
  m.left.pwmChannelB = 1;
  m.right.a = 32;  // BIN1 (PWM)
  m.right.b = 33;  // BIN2 (PWM)
  m.right.pwmChannelA = 2;
  m.right.pwmChannelB = 3;
  m.enable = 23;  // nSLEEP (+ външен 10 kΩ pull-down)
  m.enableActiveHigh = true;
  m.pwmFrequencyHz = 20000;
  m.pwmResolutionBits = 10;
  m.directionChangeDelayMs = 50;
  return m;
}

#elif defined(BDS_PROFILE_L298N)
// L298N: биполярен драйвер, пад на напрежение ~2 V (при 6 V батерии моторите получават ~4 V!).
// ENA/ENB трябва да са със свален jumper и свързани към ESP32. PWM 1 kHz (L298 е бавен).
constexpr bds::proto::HwProfile PROFILE = bds::proto::HwProfile::L298N;
constexpr bool MOTORS_PHYSICAL = true;
inline bds::MotorPinMap motorPins() {
  bds::MotorPinMap m;
  m.left.a = 25;    // IN1
  m.left.b = 26;    // IN2
  m.left.pwm = 27;  // ENA (+ външен 10 kΩ pull-down)
  m.left.pwmChannelA = 0;
  m.right.a = 32;    // IN3
  m.right.b = 33;    // IN4
  m.right.pwm = 14;  // ENB (+ външен 10 kΩ pull-down)
  m.right.pwmChannelA = 1;
  m.enable = bds::kNoPin;
  m.pwmFrequencyHz = 1000;
  m.pwmResolutionBits = 10;
  m.directionChangeDelayMs = 150;
  return m;
}

#elif defined(BDS_PROFILE_L293D)
// L293D DIP-16 (TI SLRS008): 600 mA продължително / 1.2 A пик на канал, пад ~2.6 V при 600 mA,
// VCC1 (пин 16) = 5 V логика (4.5–7 V), VCC2 (пин 8) = моторно захранване, пинове 4,5,12,13 = GND.
// ВАРИАНТ A (по подразбиране): ЕДИН мотор на канал — само M1 (преден ляв) на OUT1/OUT2 и
// M2 (преден десен) на OUT3/OUT4. M3/M4 НЕ се свързват към този L293D.
// PWM 1 kHz (L293D превключва до ~5 kHz). Моторите са ЗАКЛЮЧЕНИ без -DBDS_MOTOR_HW_UNLOCK=1.
constexpr bds::proto::HwProfile PROFILE = bds::proto::HwProfile::L293D;
constexpr bool MOTORS_PHYSICAL = true;
inline bds::MotorPinMap motorPins() {
  bds::MotorPinMap m;
  m.left.a = 25;    // IN1 (пин 2)
  m.left.b = 26;    // IN2 (пин 7)
  m.left.pwm = 27;  // EN1 (пин 1) + 10 kΩ към GND
  m.left.pwmChannelA = 0;
  m.right.a = 32;    // IN3 (пин 10)
  m.right.b = 33;    // IN4 (пин 15)
  m.right.pwm = 14;  // EN2 (пин 9) + 10 kΩ към GND
  m.right.pwmChannelA = 1;
  m.enable = bds::kNoPin;
  m.pwmFrequencyHz = 1000;
  m.pwmResolutionBits = 10;
  m.directionChangeDelayMs = 150;
#if BDS_SWAP_SIDES
  // Моторите са физически разменени (потребител, 01.12.2026): логическа ЛЯВА страна -> канал IN3/IN4/EN2,
  // ДЯСНА -> IN1/IN2/EN1. GPIO окабеляването НЕ се променя.
  const bds::MotorChannelPins t = m.left;
  m.left = m.right;
  m.right = t;
#endif
  return m;
}

#elif defined(BDS_PROFILE_CUSTOM_DRIVER)
// Шаблон. Опишете драйвера тук и реализирайте клас в lib/smartdrive_core/src/MotorDriver.*
// Докато не е реализиран, firmware стартира във FAULT (MOTOR_DRIVER_UNAVAILABLE).
constexpr bds::proto::HwProfile PROFILE = bds::proto::HwProfile::CUSTOM_DRIVER;
constexpr bool MOTORS_PHYSICAL = true;
inline bds::MotorPinMap motorPins() { return bds::MotorPinMap{}; }
#endif

#if !defined(BDS_PROFILE_SIMULATION)
#if !defined(BDS_PROFILE_SAFE_NO_MOTORS)
constexpr bool FEATURE_ULTRASONIC = BDS_ENABLE_ULTRASONIC;
constexpr bool FEATURE_SERVO = BDS_ENABLE_SERVO;
constexpr bool FEATURE_CURRENT = BDS_ENABLE_CURRENT_SENSOR;
constexpr bool FEATURE_IMU = BDS_ENABLE_IMU;
constexpr bool SENSORS_SIMULATED = false;
#endif
#endif
constexpr bool ULTRASONIC_ON_SERVO = BDS_ULTRASONIC_ON_SERVO;
constexpr bool MOTORS_LOCKED = !BDS_MOTOR_HW_UNLOCK;
constexpr bool ACTUATOR_TESTS_UNLOCKED = BDS_ALLOW_ACTUATOR_TESTS;
constexpr bool BENCH_TEST = BDS_BENCH_TEST;
constexpr uint8_t BENCH_MAX_PCT = BDS_BENCH_TEST ? BDS_BENCH_MAX_PCT : 100;
constexpr uint16_t BENCH_PULSE_MS = BDS_BENCH_TEST ? BDS_BENCH_PULSE_MS : 0;
constexpr uint16_t BENCH_COOLDOWN_MS = BDS_BENCH_TEST ? BDS_BENCH_COOLDOWN_MS : 0;

// Статични проверки (грешка при компилация вместо грешка в схемата).
static_assert(!(PIN_US_ECHO >= 6 && PIN_US_ECHO <= 11), "flash pin");
static_assert(PIN_CURRENT_ADC >= 32 && PIN_CURRENT_ADC <= 39, "ACS712 трябва да е на ADC1");
static_assert(SERVO_PWM_CHANNEL / 2 != 0 && SERVO_PWM_CHANNEL / 2 != 1, "сервото не трябва да дели LEDC таймер с моторите");

}  // namespace hw

namespace hw {
// I2C (MPU6050) не трябва да се застъпва с моторните или сензорните изводи.
constexpr bool pinFree(int8_t p) {
  for (int8_t m : MOTOR_RESERVED_PINS) if (m == p) return false;
  return p != PIN_US_TRIGGER && p != PIN_US_ECHO && p != PIN_SERVO && p != PIN_CURRENT_ADC;
}
static_assert(pinFree(PIN_I2C_SDA) && pinFree(PIN_I2C_SCL), "I2C конфликт с друг извод");
}  // namespace hw
