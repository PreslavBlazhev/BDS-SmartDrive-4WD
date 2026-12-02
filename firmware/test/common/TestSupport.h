// Общи помощни класове за native тестовете.
#pragma once
#include <map>
#include <string>
#include <vector>

#include "Hal.h"
#include "Protocol.h"
#include "SmartDriveCore.h"

namespace testsupport {

using namespace bds;

struct FakeHal : public IHal {
  std::map<int, bool> isOutput;
  std::map<int, bool> level;
  std::map<int, float> duty;          // по канал
  std::map<int, int> channelPin;      // канал -> извод
  std::map<int, uint32_t> channelFreq;
  std::vector<std::string> ops;
  bool failPwm = false;
  void pinOutput(int8_t pin) override { isOutput[pin] = true; ops.push_back("out " + std::to_string(pin)); }
  void digitalOut(int8_t pin, bool high) override { level[pin] = high; }
  bool pwmSetup(uint8_t ch, uint32_t f, uint8_t, int8_t pin) override {
    if (failPwm) return false;
    channelPin[ch] = pin;
    channelFreq[ch] = f;
    duty[ch] = 0;
    return true;
  }
  void pwmWrite(uint8_t ch, float d) override { duty[ch] = d; }
};

struct Frame {
  Channel ch;
  std::vector<uint8_t> bytes;
  uint8_t type() const { return bytes.size() > 1 ? bytes[1] : 0; }
};

struct FakeSink : public IFrameSink {
  std::vector<Frame> frames;
  void send(Channel ch, const uint8_t* d, size_t n) override { frames.push_back({ch, std::vector<uint8_t>(d, d + n)}); }
  void clear() { frames.clear(); }
  int count(MsgType t) const {
    int n = 0;
    for (auto& f : frames) n += f.type() == static_cast<uint8_t>(t);
    return n;
  }
  const Frame* last(MsgType t) const {
    for (auto it = frames.rbegin(); it != frames.rend(); ++it)
      if (it->type() == static_cast<uint8_t>(t)) return &*it;
    return nullptr;
  }
  // Код на последния ERROR (или -1)
  int lastErrorCode() const {
    auto f = last(MsgType::ERROR);
    return f ? f->bytes[7] : -1;
  }
  bool hasEvent(SafetyEvent e) const {
    for (auto& f : frames)
      if (f.type() == static_cast<uint8_t>(MsgType::SAFETY_EVENT) && f.bytes[4] == static_cast<uint8_t>(e)) return true;
    return false;
  }
};

inline std::vector<uint8_t> fromHex(const char* hex) {
  std::vector<uint8_t> out;
  std::string h(hex);
  for (size_t i = 0; i + 1 < h.size(); i += 2) out.push_back(static_cast<uint8_t>(std::stoi(h.substr(i, 2), nullptr, 16)));
  return out;
}

inline std::string toHex(const uint8_t* d, size_t n) {
  static const char* k = "0123456789ABCDEF";
  std::string s;
  for (size_t i = 0; i < n; ++i) {
    s += k[d[i] >> 4];
    s += k[d[i] & 15];
  }
  return s;
}

// Тестов "клиент": кодира команди и ги подава на ядрото.
struct Rig {
  FakeHal hal;
  FakeSink sink;
  MemorySettingsStore store;
  VirtualMotorDriver vdriver{proto::HwProfile::SIMULATION};
  IMotorDriver* driver = &vdriver;
  CoreConfig cfg;
  SmartDriveCore* core = nullptr;
  uint32_t now = 1000;
  uint16_t seq = 1;

  explicit Rig(Features f = Features{}, IMotorDriver* d = nullptr, bool begin = true) {
    if (d) driver = d;
    cfg.profile = driver->profile();
    cfg.features = f;
    cfg.deviceId = 0x12345678;
    core = new SmartDriveCore(*driver, store, sink, &hal, cfg, 13, 6);
    if (begin) core->begin(now);
  }
  ~Rig() { delete core; }
  Rig(const Rig&) = delete;
  Rig& operator=(const Rig&) = delete;

  void rebuild() {  // симулира рестарт на ESP32 (настройките остават в store)
    delete core;
    sink.clear();
    vdriver = VirtualMotorDriver(proto::HwProfile::SIMULATION);
    core = new SmartDriveCore(*driver, store, sink, &hal, cfg, 13, 6);
    core->begin(now);
  }

  void send(MsgType t, Channel ch = Channel::SYSTEM, uint8_t a = 0, int16_t v = 0, int8_t l = 0, int8_t r = 0,
            uint8_t flags = 0) {
    Command c;
    c.version = proto::kProtocolVersion;
    c.type = static_cast<uint8_t>(t);
    c.seq = seq++;
    c.u8a = a;
    c.i16 = v;
    c.left = l;
    c.right = r;
    c.flags = flags;
    uint8_t buf[20];
    size_t n = encodeCommand(c, buf, sizeof(buf));
    core->onFrame(ch, buf, n, now);
  }
  void drive(int8_t l, int8_t r, uint8_t flags = 0) { send(MsgType::DRIVE, Channel::DRIVE, 0, 0, l, r, flags); }
  void connect() { core->onClientConnected(now); }
  void hello() { send(MsgType::HELLO, Channel::SYSTEM, 3); }
  void arm() { send(MsgType::ARM); }
  void connectAndArm() {
    connect();
    hello();
    arm();
  }
  // Изминава времето на стъпки от stepMs, като вика tick().
  void advance(uint32_t ms, uint32_t stepMs = 10) {
    for (uint32_t t = 0; t < ms; t += stepMs) {
      now += stepMs;
      core->tick(now);
    }
  }
  // Изминава времето, като през 50 ms изпраща DRIVE (активно управление).
  void driveFor(int8_t l, int8_t r, uint32_t ms) {
    for (uint32_t t = 0; t < ms; t += 50) {
      drive(l, r);
      advance(50);
    }
  }
  float outL() const { return core->motors().output(Side::LEFT); }
  float outR() const { return core->motors().output(Side::RIGHT); }
  proto::State state() const { return core->state(); }
};

}  // namespace testsupport
