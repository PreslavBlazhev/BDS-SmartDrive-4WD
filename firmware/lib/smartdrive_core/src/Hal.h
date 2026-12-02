// BDS SmartDrive 4WD — Hardware Abstraction Layer.
// Ядрото никога не вика Arduino функции директно; ESP32 и тестовете подават своя реализация.
#pragma once
#include <stdint.h>

namespace bds {

class IHal {
 public:
  virtual ~IHal() = default;
  virtual void pinOutput(int8_t pin) = 0;
  virtual void digitalOut(int8_t pin, bool high) = 0;
  // PWM: конфигурира канал и го закача към извод.
  virtual bool pwmSetup(uint8_t channel, uint32_t freqHz, uint8_t resolutionBits, int8_t pin) = 0;
  // duty в диапазон [0.0, 1.0]
  virtual void pwmWrite(uint8_t channel, float duty) = 0;
};

class ILogger {
 public:
  virtual ~ILogger() = default;
  virtual void log(const char* msg) = 0;
};

class NullLogger : public ILogger {
 public:
  void log(const char*) override {}
};

}  // namespace bds
