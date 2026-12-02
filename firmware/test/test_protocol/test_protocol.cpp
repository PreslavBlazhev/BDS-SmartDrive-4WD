// T34 Protocol encoding/decoding, T35 Sequence rollover, T17/T18 invalid frames — срещу общите тестови вектори.
#include <unity.h>

#include "../common/ProtocolVectors.h"
#include "../common/TestSupport.h"

using namespace bds;
using namespace testsupport;

void setUp() {}
void tearDown() {}

void test_crc8_check_value() {
  const uint8_t s[] = {'1', '2', '3', '4', '5', '6', '7', '8', '9'};
  TEST_ASSERT_EQUAL_HEX8(0xF4, crc8(s, sizeof(s)));
}

void test_T34_valid_vectors_roundtrip() {
  for (const auto& v : vectors::kValid) {
    auto bytes = fromHex(v.hex);
    TEST_ASSERT_EQUAL_MESSAGE(proto::frameLength(v.type), bytes.size(), v.desc);
    TEST_ASSERT_TRUE_MESSAGE(bytes.size() <= 20, v.desc);  // минимален ATT payload
    if (proto::isAppToDevice(v.type)) {
      Command c;
      TEST_ASSERT_EQUAL_MESSAGE(0, static_cast<int>(decodeCommand(bytes.data(), bytes.size(), c)), v.desc);
      TEST_ASSERT_EQUAL_MESSAGE(v.seq, c.seq, v.desc);
      uint8_t out[20];
      size_t n = encodeCommand(c, out, sizeof(out));
      TEST_ASSERT_EQUAL_STRING_MESSAGE(v.hex, toHex(out, n).c_str(), v.desc);
      if (v.type == static_cast<uint8_t>(MsgType::DRIVE)) {
        TEST_ASSERT_EQUAL(v.f[0], c.left);
        TEST_ASSERT_EQUAL(v.f[1], c.right);
        TEST_ASSERT_EQUAL(v.f[2], c.flags);
      }
    } else {
      // device -> app: FrameWriter трябва да произведе същите байтове от полетата.
      FrameWriter w(static_cast<MsgType>(v.type), v.seq);
      const uint8_t* p = bytes.data() + 4;
      // Пресъздаваме от полетата, използвайки размерите в кадъра (u32 само в TELEMETRY_STATE/DEVICE_INFO)
      switch (static_cast<MsgType>(v.type)) {
        case MsgType::TELEMETRY_STATE:
          for (int i = 0; i < 8; ++i) w.u8(static_cast<uint8_t>(v.f[i]));
          w.u32(static_cast<uint32_t>(v.f[8]));
          break;
        case MsgType::TELEMETRY_SENSORS:
          w.u16(v.f[0]).u8(v.f[1]).u8(v.f[2]).i16(v.f[3]).u8(v.f[4]).u16(v.f[5]).i16(v.f[6]).u16(v.f[7]);
          break;
        case MsgType::RADAR_POINT: w.u8(v.f[0]).u16(v.f[1]).u8(v.f[2]); break;
        case MsgType::DIAGNOSTICS:
          w.u16(v.f[0]).u16(v.f[1]).u16(v.f[2]).u16(v.f[3]).u8(v.f[4]).u8(v.f[5]).u8(v.f[6]);
          break;
        case MsgType::DEVICE_INFO:
          for (int i = 0; i < 6; ++i) w.u8(v.f[i]);
          w.u32(static_cast<uint32_t>(v.f[6]));
          break;
        case MsgType::CONFIG_VALUE: w.u8(v.f[0]).i16(v.f[1]).u8(v.f[2]); break;
        case MsgType::ACK:
        case MsgType::ERROR: w.u8(v.f[0]).u16(v.f[1]).u8(v.f[2]); break;
        case MsgType::SAFETY_EVENT: w.u8(v.f[0]).u8(v.f[1]).u8(v.f[2]); break;
        case MsgType::IMU_MOTION:
          for (int i = 0; i < 6; ++i) w.i16(static_cast<int16_t>(v.f[i]));
          w.u8(v.f[6]);
          break;
        case MsgType::IMU_ATTITUDE:
          for (int i = 0; i < 4; ++i) w.i16(static_cast<int16_t>(v.f[i]));
          w.u8(v.f[4]).u8(v.f[5]);
          break;
        case MsgType::TELEMETRY_POWER:
          w.i16(v.f[0]).i16(v.f[1]).u8(v.f[2]).u16(v.f[3]).u8(v.f[4]).u8(v.f[5]).u8(v.f[6]).u8(v.f[7]);
          break;
        case MsgType::DTC_ENTRY:
          w.u8(v.f[0]).u8(v.f[1]).u8(v.f[2]).u32(static_cast<uint32_t>(v.f[3])).u32(static_cast<uint32_t>(v.f[4]));
          break;
        case MsgType::FREEZE_FRAME:
          w.u8(v.f[0]).u32(static_cast<uint32_t>(v.f[1])).u8(v.f[2]).i8(v.f[3]).i8(v.f[4]).u16(v.f[5]).i16(v.f[6]).i8(v.f[7]).i8(v.f[8]);
          break;
        default: TEST_FAIL_MESSAGE(v.desc);
      }
      (void)p;
      TEST_ASSERT_TRUE_MESSAGE(w.finish() > 0, v.desc);
      TEST_ASSERT_EQUAL_STRING_MESSAGE(v.hex, toHex(w.data(), w.size()).c_str(), v.desc);
    }
  }
}

void test_T17_T18_invalid_vectors_rejected() {
  for (const auto& v : vectors::kInvalid) {
    auto bytes = fromHex(v.hex);
    Command c;
    auto e = decodeCommand(bytes.empty() ? nullptr : bytes.data(), bytes.size(), c);
    TEST_ASSERT_EQUAL_MESSAGE(v.expectedError, static_cast<int>(e), v.desc);
  }
}

void test_T35_sequence_vectors() {
  for (const auto& v : vectors::kSeq) {
    TEST_ASSERT_EQUAL(v.isNewer, seqIsNewer(v.last, v.incoming));
  }
}

void test_all_messages_fit_min_att_payload() {
  for (int t = 0; t < 256; ++t) TEST_ASSERT_TRUE(proto::frameLength(static_cast<uint8_t>(t)) <= 20);
}

int main(int, char**) {
  UNITY_BEGIN();
  RUN_TEST(test_crc8_check_value);
  RUN_TEST(test_T34_valid_vectors_roundtrip);
  RUN_TEST(test_T17_T18_invalid_vectors_rejected);
  RUN_TEST(test_T35_sequence_vectors);
  RUN_TEST(test_all_messages_fit_min_att_payload);
  return UNITY_END();
}
