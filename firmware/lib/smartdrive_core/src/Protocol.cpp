#include "Protocol.h"

namespace bds {

using proto::ErrorCode;
using proto::MsgType;

uint8_t crc8(const uint8_t* data, size_t len) {
  uint8_t crc = 0x00;
  for (size_t i = 0; i < len; ++i) {
    crc ^= data[i];
    for (int b = 0; b < 8; ++b) {
      crc = (crc & 0x80) ? static_cast<uint8_t>((crc << 1) ^ 0x07) : static_cast<uint8_t>(crc << 1);
    }
  }
  return crc;
}

bool peekHeader(const uint8_t* data, size_t len, uint8_t& type, uint16_t& seq) {
  if (len < proto::kHeaderSize) return false;
  type = data[1];
  seq = rdU16(data + 2);
  return true;
}

ErrorCode decodeCommand(const uint8_t* data, size_t len, Command& out) {
  if (data == nullptr || len < proto::kHeaderSize + 1u) return ErrorCode::BAD_LENGTH;
  if (len > proto::kMaxFrameSize) return ErrorCode::BAD_LENGTH;
  out = Command{};
  out.version = data[0];
  out.type = data[1];
  out.seq = rdU16(data + 2);

  // Версията се проверява преди всичко останало: друга версия може да има друг формат.
  if (out.version != proto::kProtocolVersion) return ErrorCode::UNSUPPORTED_VERSION;
  const uint8_t expected = proto::frameLength(out.type);
  if (expected == 0 || !proto::isAppToDevice(out.type)) {
    // Проверяваме CRC дори за непознат тип, за да различим повреда от непознато съобщение.
    if (crc8(data, len - 1) != data[len - 1]) return ErrorCode::BAD_CRC;
    return ErrorCode::UNKNOWN_TYPE;
  }
  if (len != expected) return ErrorCode::BAD_LENGTH;
  if (crc8(data, len - 1) != data[len - 1]) return ErrorCode::BAD_CRC;

  const uint8_t* p = data + proto::kHeaderSize;
  switch (static_cast<MsgType>(out.type)) {
    case MsgType::HELLO:
      out.u8a = p[0];
      break;
    case MsgType::GET_CONFIGURATION:
      out.u8a = p[0];
      break;
    case MsgType::SET_CONFIGURATION:
      out.u8a = p[0];
      out.i16 = static_cast<int16_t>(rdU16(p + 1));
      break;
    case MsgType::SET_SERVO_ANGLE:
      out.u8a = p[0];
      if (out.u8a > 180) return ErrorCode::OUT_OF_RANGE;
      break;
    case MsgType::SENSOR_SCAN:
      out.u8a = p[0];
      if (out.u8a > static_cast<uint8_t>(proto::ScanAction::CENTER)) return ErrorCode::OUT_OF_RANGE;
      break;
    case MsgType::ACTUATOR_TEST:
      out.u8a = p[0];
      out.left = static_cast<int8_t>(p[1]);
      if (out.u8a < static_cast<uint8_t>(proto::ActuatorTest::SERVO_CENTER) ||
          out.u8a > static_cast<uint8_t>(proto::ActuatorTest::RIGHT_PULSE) || out.left < -100 || out.left > 100) {
        return ErrorCode::OUT_OF_RANGE;
      }
      break;
    case MsgType::DRIVE:
      out.left = static_cast<int8_t>(p[0]);
      out.right = static_cast<int8_t>(p[1]);
      out.flags = p[2];
      if (out.left < -100 || out.left > 100 || out.right < -100 || out.right > 100) return ErrorCode::OUT_OF_RANGE;
      if (out.flags & ~proto::DriveFlag::BRAKE_ON_ZERO) return ErrorCode::OUT_OF_RANGE;
      break;
    default:
      break;  // команди без payload
  }
  return ErrorCode::OK;
}

FrameWriter::FrameWriter(MsgType type, uint16_t seq) {
  buf_[0] = proto::kProtocolVersion;
  buf_[1] = static_cast<uint8_t>(type);
  buf_[2] = static_cast<uint8_t>(seq & 0xFF);
  buf_[3] = static_cast<uint8_t>(seq >> 8);
  len_ = 4;
}

FrameWriter& FrameWriter::u8(uint8_t v) {
  if (len_ + 1 >= proto::kMaxFrameSize) {
    overflow_ = true;
    return *this;
  }
  buf_[len_++] = v;
  return *this;
}

FrameWriter& FrameWriter::u16(uint16_t v) {
  u8(static_cast<uint8_t>(v & 0xFF));
  return u8(static_cast<uint8_t>(v >> 8));
}

FrameWriter& FrameWriter::u32(uint32_t v) {
  u16(static_cast<uint16_t>(v & 0xFFFF));
  return u16(static_cast<uint16_t>(v >> 16));
}

size_t FrameWriter::finish() {
  if (overflow_) return 0;
  buf_[len_] = crc8(buf_, len_);
  len_++;
  if (len_ != proto::frameLength(buf_[1])) return 0;
  return len_;
}

size_t encodeCommand(const Command& c, uint8_t* out, size_t cap) {
  const uint8_t n = proto::frameLength(c.type);
  if (n == 0 || n > cap) return 0;
  out[0] = c.version ? c.version : proto::kProtocolVersion;
  out[1] = c.type;
  out[2] = static_cast<uint8_t>(c.seq & 0xFF);
  out[3] = static_cast<uint8_t>(c.seq >> 8);
  uint8_t* p = out + 4;
  switch (static_cast<MsgType>(c.type)) {
    case MsgType::HELLO:
    case MsgType::GET_CONFIGURATION:
    case MsgType::SET_SERVO_ANGLE:
    case MsgType::SENSOR_SCAN:
      p[0] = c.u8a;
      break;
    case MsgType::SET_CONFIGURATION:
      p[0] = c.u8a;
      p[1] = static_cast<uint8_t>(static_cast<uint16_t>(c.i16) & 0xFF);
      p[2] = static_cast<uint8_t>(static_cast<uint16_t>(c.i16) >> 8);
      break;
    case MsgType::DRIVE:
      p[0] = static_cast<uint8_t>(c.left);
      p[1] = static_cast<uint8_t>(c.right);
      p[2] = c.flags;
      break;
    case MsgType::ACTUATOR_TEST:
      p[0] = c.u8a;
      p[1] = static_cast<uint8_t>(c.left);
      break;
    default:
      break;
  }
  out[n - 1] = crc8(out, n - 1);
  return n;
}

}  // namespace bds
