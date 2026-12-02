#include "Esp32Platform.h"

#include <Wire.h>

namespace esp {

volatile uint32_t UltrasonicDriver::riseUs_ = 0;
volatile uint32_t UltrasonicDriver::pulseUs_ = 0;
volatile bool UltrasonicDriver::ready_ = false;
int8_t UltrasonicDriver::echoPin_ = -1;

void IRAM_ATTR UltrasonicDriver::isr() {
  const uint32_t t = micros();
  if (digitalRead(echoPin_)) {
    riseUs_ = t;
  } else if (riseUs_ != 0) {
    pulseUs_ = t - riseUs_;
    riseUs_ = 0;
    ready_ = true;
  }
}

void UltrasonicDriver::begin(int8_t trig, int8_t echo) {
  trig_ = trig;
  echoPin_ = echo;
  pinMode(trig_, OUTPUT);
  digitalWrite(trig_, LOW);
  pinMode(echoPin_, INPUT);  // външният делител дърпа линията към GND
  attachInterrupt(digitalPinToInterrupt(echoPin_), isr, CHANGE);
}

bool UltrasonicDriver::poll(uint32_t nowMs, float& cm) {
  if (trig_ < 0) return false;
  if (waiting_) {
    if (ready_) {
      noInterrupts();
      const uint32_t us = pulseUs_;
      ready_ = false;
      interrupts();
      waiting_ = false;
      cm = static_cast<float>(us) / 58.0f;  // скорост на звука ~343 m/s, двупосочно
      return true;
    }
    if (nowMs - trigMs_ > kTimeoutMs) {
      waiting_ = false;
      riseUs_ = 0;
      cm = -1.f;
      return true;
    }
    return false;
  }
  if (nowMs - lastTrigMs_ >= kPeriodMs) {
    lastTrigMs_ = nowMs;
    ready_ = false;
    riseUs_ = 0;
    digitalWrite(trig_, HIGH);
    delayMicroseconds(10);  // единственото кратко изчакване (10 us) — не блокира аварийното спиране
    digitalWrite(trig_, LOW);
    waiting_ = true;
    trigMs_ = nowMs;
  }
  return false;
}

// ---------------------------------------------------------------- MPU6050
bool Mpu6050Driver::writeReg(uint8_t reg, uint8_t val) {
  Wire.beginTransmission(addr_);
  Wire.write(reg);
  Wire.write(val);
  return Wire.endTransmission() == 0;
}

bool Mpu6050Driver::begin(int8_t sda, int8_t scl, uint8_t addr) {
  addr_ = addr;
  Wire.begin(sda, scl, 400000);
  Wire.setTimeOut(5);
  Wire.beginTransmission(addr_);
  Wire.write(0x75);  // WHO_AM_I
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(static_cast<int>(addr_), 1) != 1) return false;
  who_ = Wire.read();
  // Оригинален MPU6050 = 0x68; разпространени клонинги/съвместими: 0x70, 0x72, 0x98.
  if (!(who_ == 0x68 || who_ == 0x70 || who_ == 0x72 || who_ == 0x98)) return false;
  present_ = writeReg(0x6B, 0x01)       // PWR_MGMT_1: събуждане, PLL с X жироскопа
             && writeReg(0x1A, 0x03)    // CONFIG: DLPF ~44 Hz
             && writeReg(0x19, 0x09)    // SMPLRT_DIV: 100 Hz
             && writeReg(0x1B, 0x08)    // GYRO_CONFIG: ±500 °/s
             && writeReg(0x1C, 0x10);   // ACCEL_CONFIG: ±8 g
  return present_;
}

int Mpu6050Driver::poll(uint32_t nowMs, bds::ImuRaw& out) {
  if (nowMs - lastMs_ < 10) return 0;
  lastMs_ = nowMs;
  if (!present_) {
    if (nowMs - lastRetryMs_ < 1000) return -1;  // опит за повторно свързване веднъж в секунда
    lastRetryMs_ = nowMs;
    present_ = writeReg(0x6B, 0x01) && writeReg(0x1A, 0x03) && writeReg(0x1B, 0x08) && writeReg(0x1C, 0x10);
    if (!present_) return -1;
  }
  Wire.beginTransmission(addr_);
  Wire.write(0x3B);
  if (Wire.endTransmission(false) != 0 || Wire.requestFrom(static_cast<int>(addr_), 14) != 14) {
    present_ = false;
    return -1;
  }
  uint8_t b[14];
  for (int i = 0; i < 14; ++i) b[i] = Wire.read();
  auto be = [&](int i) { return static_cast<int16_t>((b[i] << 8) | b[i + 1]); };
  out.ax = be(0);
  out.ay = be(2);
  out.az = be(4);
  out.temp = be(6);
  out.gx = be(8);
  out.gy = be(10);
  out.gz = be(12);
  return 1;
}

}  // namespace esp

