// ============================================================================
// BDS SmartDrive 4WD — ESP32 firmware (Bulgaria Digital Services x TU Varna)
// ============================================================================
// Неблокираща архитектура: loop() се изпълнява ~1000 пъти/s (vTaskDelay(1)).
// Ред в един цикъл: BLE опашка -> сензори -> (симулация) -> core.tick() -> сериен терминал.
// Моторите стартират ИЗКЛЮЧЕНИ (DISARMED). Виж docs/11_SAFETY_BG.md.
#include <Arduino.h>

#include "BleManager.h"
#include "Esp32Platform.h"
#include "HardwareConfig.h"
#include "SimWorld.h"
#include "SmartDriveCore.h"

using namespace bds;

namespace {

esp::ArduinoHal gHal;
esp::NvsSettingsStore gStore;
esp::SerialLogger gLog;
esp::UltrasonicDriver gUltrasonic;
BleManager gBle;

#if defined(BDS_PROFILE_SIMULATION) || defined(BDS_PROFILE_SAFE_NO_MOTORS)
VirtualMotorDriver gDriver(hw::PROFILE);
#elif defined(BDS_PROFILE_TB6612FNG)
Tb6612Driver gDriver(gHal, hw::motorPins());
#elif defined(BDS_PROFILE_DRV8833)
Drv8833Driver gDriver(gHal, hw::motorPins());
#elif defined(BDS_PROFILE_L298N)
L298nDriver gDriver(gHal, hw::motorPins());
#elif defined(BDS_PROFILE_L293D)
L293dDriver gDriver(gHal, hw::motorPins());
#elif defined(BDS_PROFILE_CUSTOM_DRIVER)
CustomDriverPlaceholder gDriver;
#endif

// Физическите драйвери минават през хардуерното заключване (BDS_MOTOR_HW_UNLOCK).
HardwareLockedDriver gLockedDriver(gDriver, hw::MOTORS_PHYSICAL && hw::MOTORS_LOCKED);
IMotorDriver& gActiveDriver = hw::MOTORS_PHYSICAL ? static_cast<IMotorDriver&>(gLockedDriver) : static_cast<IMotorDriver&>(gDriver);
esp::Mpu6050Driver gImu;
uint32_t gLastImuSimMs = 0;
float gSimPrevV = 0;

SmartDriveCore* gCore = nullptr;
SimWorld gSim;
uint32_t gLastSimMs = 0, gLastSimUsMs = 0, gLastCurrentMs = 0, gLastStatusMs = 0;

CoreConfig buildConfig() {
  CoreConfig c;
  c.profile = hw::PROFILE;
  c.features.ultrasonic = hw::FEATURE_ULTRASONIC;
  c.features.servo = hw::FEATURE_SERVO;
  c.features.current = hw::FEATURE_CURRENT;
  c.features.voltage = false;
  c.features.imu = hw::FEATURE_IMU;
  c.features.ultrasonicOnServo = hw::ULTRASONIC_ON_SERVO;
  c.features.actuatorTestsUnlocked = hw::ACTUATOR_TESTS_UNLOCKED;
  c.motorsLocked = !hw::MOTORS_PHYSICAL || hw::MOTORS_LOCKED;
  c.bench.maxOutputPct = hw::BENCH_MAX_PCT;
  c.bench.maxPulseMs = hw::BENCH_PULSE_MS;
  c.bench.cooldownMs = hw::BENCH_COOLDOWN_MS;
  c.deviceId = static_cast<uint32_t>(ESP.getEfuseMac() & 0xFFFFFFFFu);
#if defined(BDS_PROFILE_TB6612FNG) || defined(BDS_PROFILE_DRV8833) || defined(BDS_PROFILE_L298N) || defined(BDS_PROFILE_L293D)
  const MotorPinMap mp = hw::motorPins();
  c.hwValidation = validateHardware(&mp, true, hw::PROFILE == proto::HwProfile::DRV8833, hw::sensorPins(),
                                    hw::FEATURE_ULTRASONIC && !hw::SENSORS_SIMULATED,
                                    hw::FEATURE_SERVO && !hw::SENSORS_SIMULATED,
                                    hw::FEATURE_CURRENT && !hw::SENSORS_SIMULATED);
#else
  c.hwValidation = validateHardware(nullptr, false, false, hw::sensorPins(),
                                    hw::FEATURE_ULTRASONIC && !hw::SENSORS_SIMULATED,
                                    hw::FEATURE_SERVO && !hw::SENSORS_SIMULATED,
                                    hw::FEATURE_CURRENT && !hw::SENSORS_SIMULATED);
#endif
  return c;
}

void printStatus(uint32_t now) {
  const auto& m = gCore->motors();
  const auto& d = gCore->diagnostics();
  Serial.printf("[%8lu] state=%s fault=%u cmd=%d/%d out=%.0f/%.0f pwm=%.0f/%.0f ble=%s mtu=%u rx=%lu rej=%lu wd=%lu estop=%lu drop=%lu cut=%lu\n",
                static_cast<unsigned long>(now), stateName(gCore->state()), static_cast<unsigned>(gCore->fault()),
                gCore->commandLeft(), gCore->commandRight(), m.output(Side::LEFT), m.output(Side::RIGHT),
                m.applied(Side::LEFT), m.applied(Side::RIGHT),
                gBle.connected() ? "yes" : "no", gBle.mtu(), static_cast<unsigned long>(d.rxOk),
                static_cast<unsigned long>(d.rxRejected), static_cast<unsigned long>(d.watchdogTrips),
                static_cast<unsigned long>(d.estopCount), static_cast<unsigned long>(gBle.dropped()),
                static_cast<unsigned long>(gCore->benchCutCount()));
}

void serialConsole(uint32_t now) {
  if (!Serial.available()) return;
  const int c = Serial.read();
  switch (c) {
    case 's': printStatus(now); break;
#if defined(BDS_PROFILE_SIMULATION)
    case 'f':
      gLog.log("SIM: injected motor driver fault");
      gCore->reportMotorDriverFault(now);
      break;
    case 'u':
      gSim.sensorFailure = !gSim.sensorFailure;
      gLog.log(gSim.sensorFailure ? "SIM: ultrasonic failure ON" : "SIM: ultrasonic failure OFF");
      break;
    case 'r':
      gSim = SimWorld();
      gLog.log("SIM: world reset");
      break;
#endif
    case 'h':
    case '?':
      Serial.println("Команди: s=статус"
#if defined(BDS_PROFILE_SIMULATION)
                     ", f=симулирана авария на драйвера, u=отказ на сензора, r=нулиране на света"
#endif
      );
      break;
    default: break;
  }
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(50);
  Serial.println();
  Serial.println("==============================================");
  Serial.println(" BDS SmartDrive 4WD — Bulgaria Digital Services x TU Varna");
  Serial.printf(" firmware %s, protocol v%u, profile %s\n", proto::kFirmwareVersion, proto::kProtocolVersion,
                gDriver.name());
  Serial.printf(" sensors: ultrasonic=%d servo=%d current=%d imu=%d (simulated=%d)\n", hw::FEATURE_ULTRASONIC,
                hw::FEATURE_SERVO, hw::FEATURE_CURRENT, hw::FEATURE_IMU, hw::SENSORS_SIMULATED);
  Serial.printf(" motors: %s\n", !hw::MOTORS_PHYSICAL ? "VIRTUAL (no GPIO)"
                                  : (hw::MOTORS_LOCKED ? "PHYSICAL but HARDWARE-LOCKED" : "PHYSICAL, UNLOCKED"));
  if (BDS_SWAP_SIDES) Serial.println(" motor channels SWAPPED: LEFT -> IN3/IN4/EN2 (GPIO32/33/14), RIGHT -> IN1/IN2/EN1 (GPIO25/26/27)");
  if (hw::BENCH_TEST) {
    Serial.printf(" BENCH TEST FIRMWARE: max %u%% PWM, pulse <= %u ms, pause %u ms - WHEELS IN THE AIR ONLY\n",
                  static_cast<unsigned>(hw::BENCH_MAX_PCT), static_cast<unsigned>(hw::BENCH_PULSE_MS),
                  static_cast<unsigned>(hw::BENCH_COOLDOWN_MS));
  }
#if defined(BDS_PROFILE_SAFE_NO_MOTORS)
  // SAFE: моторните изводи активно в LOW -> всеки свързан драйвер остава забранен.
  esp::holdMotorPinsLow(hw::MOTOR_RESERVED_PINS, sizeof(hw::MOTOR_RESERVED_PINS));
#endif
  Serial.println("==============================================");

  const CoreConfig cfg = buildConfig();
  if (!cfg.hwValidation.ok) {
    Serial.printf("!!! INVALID HARDWARE CONFIG: %s (GPIO %d)\n", cfg.hwValidation.reason, cfg.hwValidation.pin);
  }
  static SmartDriveCore core(gActiveDriver, gStore, gBle, hw::SENSORS_SIMULATED ? nullptr : &gHal, cfg, hw::PIN_SERVO,
                             hw::SERVO_PWM_CHANNEL, &gLog);
  gCore = &core;
  gCore->begin(millis());

  if (hw::FEATURE_ULTRASONIC && !hw::SENSORS_SIMULATED && cfg.hwValidation.ok) {
    gUltrasonic.begin(hw::PIN_US_TRIGGER, hw::PIN_US_ECHO);
  }
  if (hw::FEATURE_CURRENT && !hw::SENSORS_SIMULATED && cfg.hwValidation.ok) {
    analogSetPinAttenuation(hw::PIN_CURRENT_ADC, ADC_11db);  // ~0..3.1 V измерим обхват
  }
  if (hw::FEATURE_IMU && !hw::SENSORS_SIMULATED && cfg.hwValidation.ok) {
    if (gImu.begin(hw::PIN_I2C_SDA, hw::PIN_I2C_SCL, hw::MPU6050_ADDR)) {
      Serial.printf("MPU6050 OK (WHO_AM_I=0x%02X)\n", gImu.whoAmI());
    } else {
      Serial.printf("MPU6050 NOT FOUND (WHO_AM_I=0x%02X) -> IMU status SENSOR_FAULT\n", gImu.whoAmI());
      if (gImu.whoAmI() != 0) gCore->onImuIdentityFailure();
    }
  }
  if (!gBle.begin()) gLog.log("BLE init FAILED");
  else gLog.log("BLE advertising as BDS-SmartDrive-4WD");
  Serial.println("Въведете 'h' за помощ.");
}

void loop() {
  const uint32_t now = millis();
  gBle.drain(*gCore, now);

  if (hw::SENSORS_SIMULATED) {
    if (now - gLastSimMs >= 20) {
      const float dt = (now - gLastSimMs) / 1000.f;
      gLastSimMs = now;
      gSim.step(gDriver.lastPercent(Side::LEFT), gDriver.lastPercent(Side::RIGHT), dt > 0.1f ? 0.1f : dt);
    }
    if (now - gLastSimUsMs >= 60) {
      gLastSimUsMs = now;
      const float offsetRad =
          (gCore->servo().angle() - gCore->settings().get().servoCenter()) * 3.14159265f / 180.f;
      gCore->onUltrasonicSample(now, gSim.rangeCm(offsetRad));
    }
    if (now - gLastCurrentMs >= 20) {
      gLastCurrentMs = now;
      // Симулиран ACS712 20A при 5 V, делител 1.5: нула = 2500/1.5 mV, 100 mV/A
      const float ma = SimWorld::currentMa(gDriver.lastPercent(Side::LEFT), gDriver.lastPercent(Side::RIGHT));
      gCore->onCurrentSampleMv(now, (2500.f + ma / 1000.f * 100.f) / 1.5f);
    }
    if (now - gLastImuSimMs >= 10) {
      // Симулиран MPU6050: хоризонтално, надлъжно ускорение от промяната на скоростта, yaw rate от завоя.
      const float dt = (now - gLastImuSimMs) / 1000.f;
      gLastImuSimMs = now;
      const float l = gDriver.lastPercent(Side::LEFT), r = gDriver.lastPercent(Side::RIGHT);
      // Реалната скорост следва командата с инерция ~0.15 s (иначе спирането би изглеждало като удар).
      const float vCmd = (l + r) / 200.f * SimWorld::kMaxSpeedMps;
      const float k = dt / 0.15f > 1.f ? 1.f : dt / 0.15f;
      const float v = gSimPrevV + (vCmd - gSimPrevV) * k;
      const float axG = dt > 0 ? (v - gSimPrevV) / dt / 9.81f : 0.f;
      gSimPrevV = v;
      const float wDps = (r - l) / 100.f * SimWorld::kMaxSpeedMps / SimWorld::kTrackM * 0.5f * 57.3f;
      ImuRaw raw;
      raw.ax = static_cast<int16_t>(axG * ImuManager::kAccelLsbPerG);
      raw.az = static_cast<int16_t>(ImuManager::kAccelLsbPerG);
      raw.gz = static_cast<int16_t>(wDps * ImuManager::kGyroLsbPerDps);
      raw.temp = static_cast<int16_t>((25.f - 36.53f) * 340.f);
      gCore->onImuSample(now, raw);
    }
  } else {
    float cm;
    if (hw::FEATURE_ULTRASONIC && gUltrasonic.poll(now, cm)) gCore->onUltrasonicSample(now, cm);
    if (hw::FEATURE_IMU) {
      ImuRaw raw;
      const int r = gImu.poll(now, raw);
      if (r > 0) gCore->onImuSample(now, raw);
      else if (r < 0) gCore->onImuError(now);
    }
    if (hw::FEATURE_CURRENT && now - gLastCurrentMs >= 10) {
      gLastCurrentMs = now;
      gCore->onCurrentSampleMv(now, static_cast<float>(analogReadMilliVolts(hw::PIN_CURRENT_ADC)));
    }
  }

  gCore->tick(now);
  serialConsole(now);
  if (now - gLastStatusMs >= 5000) {
    gLastStatusMs = now;
    printStatus(now);
  }
  vTaskDelay(1);  // отстъпва процесора на BLE задачата; цикълът остава ~1 ms
}
