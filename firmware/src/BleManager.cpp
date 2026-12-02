#include "BleManager.h"

#include "HardwareConfig.h"

using bds::Channel;
namespace proto = bds::proto;

#if BDS_BLE_SECURITY == 2
static constexpr uint32_t kWriteProps = NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_ENC | NIMBLE_PROPERTY::WRITE_AUTHEN;
static constexpr uint32_t kReadProps = NIMBLE_PROPERTY::READ | NIMBLE_PROPERTY::READ_ENC | NIMBLE_PROPERTY::READ_AUTHEN;
#else
static constexpr uint32_t kWriteProps = NIMBLE_PROPERTY::WRITE;
static constexpr uint32_t kReadProps = NIMBLE_PROPERTY::READ;
#endif

bool BleManager::begin() {
  queue_ = xQueueCreate(32, sizeof(Item));
  if (!queue_) return false;

  NimBLEDevice::init(proto::kDeviceName);
  NimBLEDevice::setPower(ESP_PWR_LVL_P6);
  NimBLEDevice::setMTU(185);
#if BDS_BLE_SECURITY == 2
  NimBLEDevice::setSecurityAuth(true, true, true);  // bonding, MITM, secure connections
  NimBLEDevice::setSecurityPasskey(BDS_BLE_PASSKEY);
  NimBLEDevice::setSecurityIOCap(BLE_HS_IO_DISPLAY_ONLY);
#endif

  server_ = NimBLEDevice::createServer();
  server_->setCallbacks(this, false);
  server_->advertiseOnDisconnect(true);

  NimBLEService* svc = server_->createService(proto::kUuidService);
  drive_ = svc->createCharacteristic(proto::kUuidDrive, kWriteProps | NIMBLE_PROPERTY::WRITE_NR);
  system_ = svc->createCharacteristic(proto::kUuidSystem, kWriteProps);
  telemetry_ = svc->createCharacteristic(proto::kUuidTelemetry, NIMBLE_PROPERTY::NOTIFY);
  config_ = svc->createCharacteristic(proto::kUuidConfiguration, NIMBLE_PROPERTY::NOTIFY | kReadProps);
  devinfo_ = svc->createCharacteristic(proto::kUuidDeviceInfo, kReadProps | NIMBLE_PROPERTY::NOTIFY);
  events_ = svc->createCharacteristic(proto::kUuidEvents, NIMBLE_PROPERTY::NOTIFY);
  drive_->setCallbacks(this);
  system_->setCallbacks(this);
  svc->start();

  // Advertising: флагове + 128-bit UUID на услугата (21 байта); името е в scan response.
  NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
  NimBLEAdvertisementData ad;
  ad.setFlags(BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP);
  ad.setCompleteServices(NimBLEUUID(proto::kUuidService));
  NimBLEAdvertisementData scan;
  scan.setName(proto::kDeviceName);
  adv->setAdvertisementData(ad);
  adv->setScanResponseData(scan);
  return adv->start();
}

void BleManager::enqueue(const Item& it, bool front) {
  const BaseType_t ok = front ? xQueueSendToFront(queue_, &it, 0) : xQueueSendToBack(queue_, &it, 0);
  if (ok != pdTRUE) dropped_ = dropped_ + 1;
}

void BleManager::onConnect(NimBLEServer* s, ble_gap_conn_desc* desc) {
  connected_ = true;
  // 15..30 ms интервал, supervision timeout 2 s.
  s->updateConnParams(desc->conn_handle, 12, 24, 0, 200);
  Item it{1, 0, 0, {}};
  enqueue(it, false);
}

void BleManager::onDisconnect(NimBLEServer*, ble_gap_conn_desc*) {
  connected_ = false;
  mtu_ = 23;
  Item it{2, 0, 0, {}};
  enqueue(it, true);  // прекъсването спира моторите -> приоритет
}

void BleManager::onMTUChange(uint16_t mtu, ble_gap_conn_desc*) { mtu_ = mtu; }

void BleManager::onWrite(NimBLECharacteristic* c, ble_gap_conn_desc*) {
  const NimBLEAttValue v = c->getValue();
  Item it{};
  it.kind = 0;
  it.ch = static_cast<uint8_t>(c == drive_ ? Channel::DRIVE : Channel::SYSTEM);
  const size_t n = v.length();
  it.len = static_cast<uint8_t>(n > sizeof(it.data) ? sizeof(it.data) : n);
  memcpy(it.data, v.data(), it.len > 20 ? 20 : it.len);
  const bool estop = n >= 2 && v.data()[1] == static_cast<uint8_t>(proto::MsgType::EMERGENCY_STOP);
  enqueue(it, estop);
}

uint32_t BleManager::onPassKeyRequest() { return BDS_BLE_PASSKEY; }
bool BleManager::onConfirmPIN(uint32_t) { return true; }
void BleManager::onAuthenticationComplete(ble_gap_conn_desc* desc) {
#if BDS_BLE_SECURITY == 2
  if (!desc->sec_state.encrypted) server_->disconnect(desc->conn_handle);
#endif
}

int BleManager::drain(bds::SmartDriveCore& core, uint32_t nowMs) {
  Item it;
  int n = 0;
  while (n < 16 && xQueueReceive(queue_, &it, 0) == pdTRUE) {
    n++;
    switch (it.kind) {
      case 1: core.onClientConnected(nowMs); break;
      case 2: core.onClientDisconnected(nowMs); break;
      default: core.onFrame(static_cast<Channel>(it.ch), it.data, it.len, nowMs); break;
    }
  }
  return n;
}

void BleManager::send(Channel ch, const uint8_t* data, size_t len) {
  NimBLECharacteristic* c = nullptr;
  switch (ch) {
    case Channel::TELEMETRY: c = telemetry_; break;
    case Channel::CONFIGURATION: c = config_; break;
    case Channel::DEVICE_INFO: c = devinfo_; break;
    case Channel::EVENTS: c = events_; break;
    default: return;
  }
  if (!c) return;
  c->setValue(data, len);
  if (connected_) c->notify();
}
