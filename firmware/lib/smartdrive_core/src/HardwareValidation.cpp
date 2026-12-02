#include "HardwareValidation.h"

#include <initializer_list>

namespace bds {

namespace {
struct Collector {
  int8_t pins[16];
  uint8_t n = 0;
  HwValidationResult res;
  void fail(const char* why, int8_t p) {
    if (res.ok) {
      res.ok = false;
      res.reason = why;
      res.pin = p;
    }
  }
  void output(int8_t p, bool motorSignal) {
    if (p == kNoPin) return;
    if (!isValidEsp32Gpio(p)) return fail("несъществуващ GPIO", p);
    if (isFlashPin(p)) return fail("GPIO6-11 са заети от SPI flash", p);
    if (isInputOnlyPin(p)) return fail("GPIO34-39 са само входове", p);
    if (motorSignal && isStrappingPin(p)) return fail("strapping pin за моторен сигнал", p);
    add(p);
  }
  void input(int8_t p) {
    if (p == kNoPin) return;
    if (!isValidEsp32Gpio(p)) return fail("несъществуващ GPIO", p);
    if (isFlashPin(p)) return fail("GPIO6-11 са заети от SPI flash", p);
    add(p);
  }
  void add(int8_t p) {
    for (uint8_t i = 0; i < n; ++i) {
      if (pins[i] == p) return fail("един GPIO е използван два пъти", p);
    }
    if (n < 16) pins[n++] = p;
  }
};
}  // namespace

HwValidationResult validateHardware(const MotorPinMap* m, bool motorsUsed, bool drv8833, const SensorPins& s,
                                    bool ultrasonic, bool servo, bool current) {
  Collector c;
  uint8_t channels[8];
  uint8_t nch = 0;
  auto useChannel = [&](uint8_t ch) {
    if (ch > 15) return c.fail("невалиден LEDC канал", -1);
    for (uint8_t i = 0; i < nch; ++i) {
      if (channels[i] == ch) return c.fail("LEDC каналът е използван два пъти", -1);
    }
    if (nch < 8) channels[nch++] = ch;
  };
  if (motorsUsed) {
    if (m == nullptr) {
      c.fail("липсва pin map за мотори", -1);
      return c.res;
    }
    for (const MotorChannelPins* chp : {&m->left, &m->right}) {
      c.output(chp->a, true);
      c.output(chp->b, true);
      if (!drv8833) {
        c.output(chp->pwm, true);
        useChannel(chp->pwmChannelA);
      } else {
        useChannel(chp->pwmChannelA);
        useChannel(chp->pwmChannelB);
      }
    }
    c.output(m->enable, true);
    if (m->pwmFrequencyHz < 100 || m->pwmFrequencyHz > 40000) c.fail("PWM честота извън 100 Hz..40 kHz", -1);
    if (m->pwmResolutionBits < 8 || m->pwmResolutionBits > 12) c.fail("PWM резолюция извън 8..12 бита", -1);
  }
  if (ultrasonic) {
    c.output(s.usTrigger, false);
    c.input(s.usEcho);
  }
  if (servo) {
    c.output(s.servo, false);
    useChannel(s.servoPwmChannel);
    // Сервото е на 50 Hz: трябва да е на различен LEDC таймер от моторите (канали 2k и 2k+1 делят таймер).
    if (motorsUsed && m != nullptr) {
      const uint8_t servoTimer = (s.servoPwmChannel / 2) % 4;
      for (uint8_t i = 0; i < nch; ++i) {
        if (channels[i] != s.servoPwmChannel && (channels[i] / 2) % 4 == servoTimer) {
          c.fail("сервото споделя LEDC таймер с моторите", s.servo);
        }
      }
    }
  }
  if (current) {
    // ACS712 трябва да е на ADC1 (GPIO32-39) — ADC2 не работи при активно радио.
    if (s.currentAdc < 32 || s.currentAdc > 39) c.fail("ACS712 трябва да е на ADC1 (GPIO32-39)", s.currentAdc);
    c.input(s.currentAdc);
  }
  return c.res;
}

}  // namespace bds
