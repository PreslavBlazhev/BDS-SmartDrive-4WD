// BDS SmartDrive 4WD — Motor Controller (differential drive / skid steering).
//
// Логически вход: left/right в диапазон -100..+100 (signed %).
// Обработка: max speed -> trim -> плавно ускорение/забавяне -> безопасна смяна на посоката
//            -> минимална ефективна скорост -> инверсия -> IMotorDriver.
#pragma once
#include <stdint.h>

#include "MotorDriver.h"
#include "Settings.h"

namespace bds {

class MotorController {
 public:
  explicit MotorController(IMotorDriver& driver) : driver_(driver) {}

  void configure(const Settings& s);
  // Нова цел (логически проценти). Ограничава се до ±100.
  void setTargets(int left, int right, bool brakeOnZero);
  // Нормално спиране: цел 0, плавно забавяне.
  void stopSmooth() { setTargets(0, 0, false); }
  // Незабавно изключване (watchdog / disarm / disconnect): изходи 0, драйвер забранен.
  void cutOutputs();
  // Аварийно спиране: заобикаля рампата, драйверът -> safeState().
  void emergencyStop();
  // Разрешава драйвера (ARM).
  void enable();
  bool isEnabled() const { return enabled_; }
  // Твърд таван (%) на стойността към драйвера, независимо от MAX_SPEED/MIN_EFFECTIVE
  // от приложението. Използва се от тестовия firmware с ограничена мощност. 100 = без таван.
  void setHardLimit(int pct) { hardLimit_ = pct < 0 ? 0 : (pct > 100 ? 100 : pct); }
  int hardLimit() const { return hardLimit_; }

  // Трябва да се вика периодично (контролен цикъл).
  void update(uint32_t nowMs);

  float output(Side s) const { return out_[idx(s)]; }      // логически изход след рампата (%)
  float target(Side s) const { return target_[idx(s)]; }   // логическа цел след max speed/trim (%)
  float applied(Side s) const { return applied_[idx(s)]; } // стойност, подадена към драйвера (%)
  bool directionChangePending() const { return dirWait_[0] || dirWait_[1]; }
  bool isIdle() const;

  // Чисти функции — публични за тестове.
  static float applyMaxAndTrim(int cmd, Side side, int maxSpeed, int trim);
  static float applyMinEffective(float pct, int minEffective);

 private:
  static int idx(Side s) { return static_cast<int>(s); }
  void stepSide(int i, float dtS, uint32_t nowMs);

  IMotorDriver& driver_;
  int maxSpeed_ = 60, trim_ = 0, minEff_ = 0;
  int hardLimit_ = 100;
  float accel_ = 150, decel_ = 300;  // %/s
  bool invert_[2] = {false, false};
  uint16_t dirDelayMs_ = 100;
  float target_[2] = {0, 0};
  float out_[2] = {0, 0};
  float applied_[2] = {0, 0};
  int8_t lastSign_[2] = {0, 0};
  uint32_t zeroSince_[2] = {0, 0};
  bool dirWait_[2] = {false, false};
  bool brakeOnZero_ = false;
  bool enabled_ = false;
  bool haveTime_ = false;
  uint32_t lastMs_ = 0;
};

}  // namespace bds
