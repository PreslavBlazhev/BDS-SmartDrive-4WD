// BDS SmartDrive 4WD — проверка на хардуерната конфигурация (pin map) за класически ESP32.
#pragma once
#include <stdint.h>

#include "MotorDriver.h"

namespace bds {

struct SensorPins {
  int8_t usTrigger = kNoPin;
  int8_t usEcho = kNoPin;
  int8_t servo = kNoPin;
  uint8_t servoPwmChannel = 6;
  int8_t currentAdc = kNoPin;
};

struct HwValidationResult {
  bool ok = true;
  const char* reason = "OK";
  int8_t pin = kNoPin;
};

// Изводи, свързани с SPI flash на модулите ESP32-WROOM — забранени.
inline bool isFlashPin(int8_t p) { return p >= 6 && p <= 11; }
// GPIO34..39 са само входове (без изход, без вътрешни pull-up/down).
inline bool isInputOnlyPin(int8_t p) { return p >= 34 && p <= 39; }
// Boot strapping изводи — избягват се за моторни сигнали.
inline bool isStrappingPin(int8_t p) { return p == 0 || p == 2 || p == 5 || p == 12 || p == 15; }
inline bool isValidEsp32Gpio(int8_t p) {
  return (p >= 0 && p <= 39) && !(p == 20 || p == 24 || (p >= 28 && p <= 31));
}

// motorsUsed=false за SAFE/SIMULATION (моторни изводи не се конфигурират).
HwValidationResult validateHardware(const MotorPinMap* motors, bool motorsUsed, bool drv8833, const SensorPins& sensors,
                                    bool ultrasonic, bool servo, bool current);

}  // namespace bds
