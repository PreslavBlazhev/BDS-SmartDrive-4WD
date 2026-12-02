// BDS SmartDrive 4WD — ESP32 реализации: HAL (LEDC/GPIO), NVS хранилище, сериен лог,
// неблокиращ HC-SR04 (прекъсвания) и ADC за ACS712.
#pragma once
#include <Arduino.h>
#include <Preferences.h>

#include "Hal.h"
#include "Imu.h"
#include "Settings.h"

namespace esp {

class ArduinoHal : public bds::IHal {
 public:
  void pinOutput(int8_t pin) override {
    if (pin >= 0) pinMode(pin, OUTPUT);
  }
  void digitalOut(int8_t pin, bool high) override {
    if (pin >= 0) digitalWrite(pin, high ? HIGH : LOW);
  }
  bool pwmSetup(uint8_t ch, uint32_t freq, uint8_t bits, int8_t pin) override {
    if (ch >= 16 || pin < 0) return false;
    if (ledcSetup(ch, freq, bits) == 0) return false;
    ledcAttachPin(pin, ch);
    ledcWrite(ch, 0);
    bits_[ch] = bits;
    return true;
  }
  void pwmWrite(uint8_t ch, float duty) override {
    if (ch >= 16) return;
    if (duty < 0) duty = 0;
    if (duty > 1) duty = 1;
    const uint32_t maxv = (1u << bits_[ch]) - 1u;
    ledcWrite(ch, static_cast<uint32_t>(duty * maxv + 0.5f));
  }

 private:
  uint8_t bits_[16] = {10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10, 10};
};

class NvsSettingsStore : public bds::ISettingsStore {
 public:
  bool load(uint8_t* buf, uint16_t len) override {
    Preferences p;
    if (!p.begin("bds-sd", true)) return false;
    const size_t n = p.getBytesLength("cfg") == len ? p.getBytes("cfg", buf, len) : 0;
    p.end();
    return n == len;
  }
  bool save(const uint8_t* buf, uint16_t len) override {
    Preferences p;
    if (!p.begin("bds-sd", false)) return false;
    const size_t n = p.putBytes("cfg", buf, len);
    p.end();
    return n == len;
  }
};

class SerialLogger : public bds::ILogger {
 public:
  void log(const char* msg) override { Serial.printf("[%8lu] %s\n", static_cast<unsigned long>(millis()), msg); }
};

// Неблокиращ HC-SR04: 10 us trigger импулс, ехото се мери с прекъсване (CHANGE).
class UltrasonicDriver {
 public:
  void begin(int8_t trig, int8_t echo);
  // Връща true и cm (<0 = timeout), когато има ново измерване.
  bool poll(uint32_t nowMs, float& cm);

 private:
  static void IRAM_ATTR isr();
  static volatile uint32_t riseUs_;
  static volatile uint32_t pulseUs_;
  static volatile bool ready_;
  static int8_t echoPin_;
  int8_t trig_ = -1;
  bool waiting_ = false;
  uint32_t trigMs_ = 0;
  uint32_t lastTrigMs_ = 0;
  static constexpr uint32_t kPeriodMs = 60;   // >= 60 ms между измерванията (препоръка за HC-SR04)
  static constexpr uint32_t kTimeoutMs = 35;  // ~6 m двупосочно
};

// MPU6050 по I2C (Wire). Неблокиращо: една транзакция от 14 байта (~0.4 ms при 400 kHz) на 10 ms,
// I2C timeout 5 ms. Грешките се броят от ImuManager -> SENSOR_FAULT след 5 последователни.
class Mpu6050Driver {
 public:
  // false = устройството не отговаря или WHO_AM_I е неочакван.
  bool begin(int8_t sda, int8_t scl, uint8_t addr);
  // Връща: 1 = нова проба, 0 = не е време, -1 = грешка в комуникацията.
  int poll(uint32_t nowMs, bds::ImuRaw& out);
  uint8_t whoAmI() const { return who_; }
  bool present() const { return present_; }

 private:
  bool writeReg(uint8_t reg, uint8_t val);
  uint8_t addr_ = 0x68;
  uint8_t who_ = 0;
  bool present_ = false;
  uint32_t lastMs_ = 0;
  uint32_t lastRetryMs_ = 0;
};

// Задържа изводите на моторния драйвер в LOW (SAFE профил): драйверът остава забранен.
inline void holdMotorPinsLow(const int8_t* pins, size_t n) {
  for (size_t i = 0; i < n; ++i) {
    pinMode(pins[i], OUTPUT);
    digitalWrite(pins[i], LOW);
  }
}

}  // namespace esp
