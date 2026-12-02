// BDS SmartDrive 4WD — Protocol Parser / Encoder (общ за ESP32 и native тестове).
// Без Arduino зависимости. Формат: [ver u8][type u8][seq u16 LE][payload][crc8].
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "ProtocolDefs.h"

namespace bds {

uint8_t crc8(const uint8_t* data, size_t len);

// RFC 1982 serial-number arithmetic за u16: true ако incoming е по-нов от last.
inline bool seqIsNewer(uint16_t last, uint16_t incoming) {
  const uint16_t diff = static_cast<uint16_t>(incoming - last);
  return diff != 0 && diff < 0x8000u;
}

// Декодирана входяща команда (app -> device).
struct Command {
  uint8_t version = 0;
  uint8_t type = 0;
  uint16_t seq = 0;
  // Полета (използват се според типа)
  uint8_t u8a = 0;      // clientKind / param / angle / action
  int16_t i16 = 0;      // value (SET_CONFIGURATION)
  int8_t left = 0;      // DRIVE
  int8_t right = 0;     // DRIVE
  uint8_t flags = 0;    // DRIVE
};

// Валидира и декодира кадър. Връща ErrorCode::OK при успех.
// Проверява: дължина, CRC, версия, посока на типа, диапазони на полетата.
proto::ErrorCode decodeCommand(const uint8_t* data, size_t len, Command& out);

// Частичен header (за ERROR отговор при невалиден кадър) — best effort.
bool peekHeader(const uint8_t* data, size_t len, uint8_t& type, uint16_t& seq);

// Помощен клас за кодиране на изходящи кадри.
class FrameWriter {
 public:
  FrameWriter(proto::MsgType type, uint16_t seq);
  FrameWriter& u8(uint8_t v);
  FrameWriter& i8(int8_t v) { return u8(static_cast<uint8_t>(v)); }
  FrameWriter& u16(uint16_t v);
  FrameWriter& i16(int16_t v) { return u16(static_cast<uint16_t>(v)); }
  FrameWriter& u32(uint32_t v);
  // Финализира (добавя CRC). Връща дължината; 0 ако дължината не съвпада със спецификацията.
  size_t finish();
  const uint8_t* data() const { return buf_; }
  size_t size() const { return len_; }

 private:
  uint8_t buf_[proto::kMaxFrameSize];
  size_t len_ = 0;
  bool overflow_ = false;
};

// Encoders за команди (използват се от тестове и от native инструменти).
size_t encodeCommand(const Command& c, uint8_t* out, size_t cap);

// Четене на little-endian стойности.
inline uint16_t rdU16(const uint8_t* p) { return static_cast<uint16_t>(p[0] | (p[1] << 8)); }
inline uint32_t rdU32(const uint8_t* p) {
  return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
         (static_cast<uint32_t>(p[3]) << 24);
}

}  // namespace bds
