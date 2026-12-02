// BDS SmartDrive 4WD — Motor Driver Interface + драйвер-специфични реализации.
//
// ВАЖНО: профилите за TB6612FNG / DRV8833 / L298N са варианти за разработка. Те НЕ потвърждават,
// че даден драйвер е подходящ за наличните TT мотори. Активирайте ги само след валидация
// (docs/14_HARDWARE_VALIDATION_BG.md).
#pragma once
#include <stdint.h>

#include "Hal.h"
#include "ProtocolDefs.h"

namespace bds {

enum class Side : uint8_t { LEFT = 0, RIGHT = 1 };

constexpr int8_t kNoPin = -1;

// Изводи за един мотор-канал (една страна). Значението на a/b/pwm зависи от драйвера.
struct MotorChannelPins {
  int8_t a = kNoPin;    // TB6612: IN1, DRV8833: IN1 (PWM), L298N: IN1
  int8_t b = kNoPin;    // TB6612: IN2, DRV8833: IN2 (PWM), L298N: IN2
  int8_t pwm = kNoPin;  // TB6612: PWMx, DRV8833: няма, L298N: ENx
  uint8_t pwmChannelA = 0;  // LEDC канал (за pwm или за a при DRV8833)
  uint8_t pwmChannelB = 1;  // LEDC канал за b (само DRV8833)
};

struct MotorPinMap {
  MotorChannelPins left;
  MotorChannelPins right;
  int8_t enable = kNoPin;        // TB6612: STBY, DRV8833: nSLEEP, L298N: не се използва
  bool enableActiveHigh = true;  // STBY/nSLEEP са активни при HIGH
  uint32_t pwmFrequencyHz = 20000;
  uint8_t pwmResolutionBits = 10;
  uint16_t directionChangeDelayMs = 100;  // препоръчителна пауза при смяна на посоката
};

class IMotorDriver {
 public:
  virtual ~IMotorDriver() = default;
  // Конфигурира изводите и ги поставя в безопасно състояние. false = драйверът е недостъпен.
  virtual bool begin() = 0;
  // percent: -100..+100 (вече след trim/инверсия/мин. ефективна скорост). brake се прилага само при 0.
  virtual void drive(Side side, float percent, bool brake) = 0;
  // Разрешаване (STBY/nSLEEP). При false изходите са в безопасно състояние.
  virtual void setEnabled(bool enabled) = 0;
  // Незабавно безопасно състояние: всички изходи изключени, драйверът в standby, ако има такъв.
  virtual void safeState() = 0;
  virtual bool available() const = 0;
  virtual bool isPhysical() const = 0;
  virtual bool supportsBrake() const = 0;
  virtual bool enabled() const = 0;
  virtual proto::HwProfile profile() const = 0;
  virtual const char* name() const = 0;
  virtual float lastPercent(Side side) const = 0;
};

// Виртуален драйвер: SAFE_NO_MOTORS и SIMULATION. НИКОГА не докосва GPIO.
class VirtualMotorDriver : public IMotorDriver {
 public:
  explicit VirtualMotorDriver(proto::HwProfile profile) : profile_(profile) {}
  bool begin() override { safeState(); return true; }
  void drive(Side side, float percent, bool brake) override;
  void setEnabled(bool en) override { enabled_ = en; if (!en) { last_[0] = last_[1] = 0; } }
  void safeState() override { enabled_ = false; last_[0] = last_[1] = 0; brake_[0] = brake_[1] = false; }
  bool available() const override { return true; }
  bool isPhysical() const override { return false; }
  bool supportsBrake() const override { return true; }
  bool enabled() const override { return enabled_; }
  proto::HwProfile profile() const override { return profile_; }
  const char* name() const override {
    return profile_ == proto::HwProfile::SIMULATION ? "SIMULATION" : "SAFE_NO_MOTORS";
  }
  float lastPercent(Side s) const override { return last_[static_cast<int>(s)]; }
  bool lastBrake(Side s) const { return brake_[static_cast<int>(s)]; }

 private:
  proto::HwProfile profile_;
  bool enabled_ = false;
  float last_[2] = {0, 0};
  bool brake_[2] = {false, false};
};

// Общa база за физическите драйвери.
class PhysicalDriverBase : public IMotorDriver {
 public:
  PhysicalDriverBase(IHal& hal, const MotorPinMap& pins) : hal_(hal), pins_(pins) {}
  bool available() const override { return begun_; }
  bool isPhysical() const override { return true; }
  bool enabled() const override { return enabled_; }
  float lastPercent(Side s) const override { return last_[static_cast<int>(s)]; }
  const MotorPinMap& pins() const { return pins_; }

 protected:
  const MotorChannelPins& ch(Side s) const { return s == Side::LEFT ? pins_.left : pins_.right; }
  void writeEnable(bool en);
  static float clampDuty(float percent);
  IHal& hal_;
  MotorPinMap pins_;
  bool begun_ = false;
  bool enabled_ = false;
  float last_[2] = {0, 0};
};

// TB6612FNG: IN1/IN2 = посока, PWMx = скорост, STBY = разрешаване.
//   напред: IN1=H IN2=L; назад: IN1=L IN2=H; coast: IN1=L IN2=L; short brake: IN1=H IN2=H (PWM=H).
class Tb6612Driver : public PhysicalDriverBase {
 public:
  using PhysicalDriverBase::PhysicalDriverBase;
  bool begin() override;
  void drive(Side side, float percent, bool brake) override;
  void setEnabled(bool en) override;
  void safeState() override;
  bool supportsBrake() const override { return true; }
  proto::HwProfile profile() const override { return proto::HwProfile::TB6612FNG; }
  const char* name() const override { return "TB6612FNG"; }
};

// DRV8833: две входни линии на канал, PWM директно върху IN1/IN2, nSLEEP = разрешаване.
//   напред (fast decay): IN1=PWM IN2=L; назад: IN1=L IN2=PWM; coast: L/L; brake: H/H.
class Drv8833Driver : public PhysicalDriverBase {
 public:
  using PhysicalDriverBase::PhysicalDriverBase;
  bool begin() override;
  void drive(Side side, float percent, bool brake) override;
  void setEnabled(bool en) override;
  void safeState() override;
  bool supportsBrake() const override { return true; }
  proto::HwProfile profile() const override { return proto::HwProfile::DRV8833; }
  const char* name() const override { return "DRV8833"; }
};

// L298N: IN1/IN2 = посока, ENA/ENB = PWM. Няма STBY — безопасно състояние е EN=L (изисква pull-down).
//   напред: IN1=H IN2=L; назад: L/H; coast: EN=L; brake: IN1=IN2 при EN=H.
class L298nDriver : public PhysicalDriverBase {
 public:
  using PhysicalDriverBase::PhysicalDriverBase;
  bool begin() override;
  void drive(Side side, float percent, bool brake) override;
  void setEnabled(bool en) override;
  void safeState() override;
  bool supportsBrake() const override { return true; }
  proto::HwProfile profile() const override { return proto::HwProfile::L298N; }
  const char* name() const override { return "L298N"; }
};

// L293D (DIP-16): същата логика като L298N — IN1/IN2 посока, EN1/EN2 = PWM; вградени защитни диоди.
// По документацията (TI SLRS008): 600 mA продължително и 1.2 A пик на канал, пад до ~2.6 V при 600 mA,
// логическо захранване VCC1 (пин 16) = 4.5–7 V, VIH ≥ 2.3 V (3.3 V GPIO е достатъчно),
// моторно VCC2 (пин 8) = VCC1…36 V, пинове 4/5/12/13 = GND и топлоотвеждане.
class L293dDriver : public L298nDriver {
 public:
  using L298nDriver::L298nDriver;
  proto::HwProfile profile() const override { return proto::HwProfile::L293D; }
  const char* name() const override { return "L293D"; }
};

// CUSTOM: шаблон за собствен драйвер. Докато не бъде реализиран, е НЕДОСТЪПЕН -> FAULT.
class CustomDriverPlaceholder : public IMotorDriver {
 public:
  bool begin() override { return false; }
  void drive(Side, float, bool) override {}
  void setEnabled(bool) override {}
  void safeState() override {}
  bool available() const override { return false; }
  bool isPhysical() const override { return true; }
  bool supportsBrake() const override { return false; }
  bool enabled() const override { return false; }
  proto::HwProfile profile() const override { return proto::HwProfile::CUSTOM_DRIVER; }
  const char* name() const override { return "CUSTOM (не е реализиран)"; }
  float lastPercent(Side) const override { return 0; }
};

}  // namespace bds

namespace bds {

// Вариант с ЧЕТИРИ отделни канала: два двуканални драйвера (преден и заден), групирани софтуерно
// по страни. drive(LEFT) управлява левия канал и на двата драйвера. Всеки мотор има собствен канал,
// така че не се налага паралелно свързване на два мотора към един изход.
class GroupedMotorDriver : public IMotorDriver {
 public:
  GroupedMotorDriver(IMotorDriver& front, IMotorDriver& rear) : front_(front), rear_(rear) {}
  bool begin() override {
    const bool a = front_.begin();
    const bool b = rear_.begin();
    if (!(a && b)) {
      front_.safeState();
      rear_.safeState();
    }
    return a && b;
  }
  void drive(Side s, float pct, bool brake) override {
    front_.drive(s, pct, brake);
    rear_.drive(s, pct, brake);
  }
  void setEnabled(bool en) override {
    front_.setEnabled(en);
    rear_.setEnabled(en);
  }
  void safeState() override {
    front_.safeState();
    rear_.safeState();
  }
  bool available() const override { return front_.available() && rear_.available(); }
  bool isPhysical() const override { return front_.isPhysical() || rear_.isPhysical(); }
  bool supportsBrake() const override { return front_.supportsBrake() && rear_.supportsBrake(); }
  bool enabled() const override { return front_.enabled() && rear_.enabled(); }
  proto::HwProfile profile() const override { return front_.profile(); }
  const char* name() const override { return "GROUPED (4 channels)"; }
  float lastPercent(Side s) const override { return front_.lastPercent(s); }

 private:
  IMotorDriver& front_;
  IMotorDriver& rear_;
};

}  // namespace bds

namespace bds {

// ХАРДУЕРНО ЗАКЛЮЧВАНЕ на физическите мотори. Изводите се инициализират и ДЪРЖАТ в безопасно състояние
// (драйверът е забранен), но drive()/setEnabled(true) нямат ефект. Отключва се САМО при компилация с
// -DBDS_MOTOR_HW_UNLOCK=1 след попълнена валидация (docs/14). Приложението не може да го заобиколи.
class HardwareLockedDriver : public IMotorDriver {
 public:
  HardwareLockedDriver(IMotorDriver& inner, bool locked) : inner_(inner), locked_(locked) {}
  bool begin() override {
    const bool ok = inner_.begin();
    inner_.safeState();
    return ok;
  }
  void drive(Side s, float pct, bool brake) override {
    if (!locked_) inner_.drive(s, pct, brake);
  }
  void setEnabled(bool en) override {
    if (locked_ || !en) inner_.safeState();
    else inner_.setEnabled(true);
  }
  void safeState() override { inner_.safeState(); }
  bool available() const override { return inner_.available(); }
  bool isPhysical() const override { return inner_.isPhysical(); }
  bool supportsBrake() const override { return inner_.supportsBrake(); }
  bool enabled() const override { return !locked_ && inner_.enabled(); }
  proto::HwProfile profile() const override { return inner_.profile(); }
  const char* name() const override { return inner_.name(); }
  float lastPercent(Side s) const override { return locked_ ? 0.f : inner_.lastPercent(s); }
  bool locked() const { return locked_; }

 private:
  IMotorDriver& inner_;
  bool locked_;
};

}  // namespace bds
