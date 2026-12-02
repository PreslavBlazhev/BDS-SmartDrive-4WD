// BDS SmartDrive 4WD — BLE Manager (NimBLE-Arduino, GATT peripheral).
//
// Callback-ите на NimBLE работят в отделна задача (host task). Те НЕ викат ядрото директно —
// само слагат кадри/събития в FreeRTOS опашка. Ядрото се обслужва от Arduino loop().
// EMERGENCY_STOP се слага в НАЧАЛОТО на опашката (приоритет).
#pragma once
#include <Arduino.h>
#include <NimBLEDevice.h>

#include "SmartDriveCore.h"

class BleManager : public NimBLEServerCallbacks, public NimBLECharacteristicCallbacks, public bds::IFrameSink {
 public:
  bool begin();
  // Изпразва опашката към ядрото. Връща броя обработени елементи.
  int drain(bds::SmartDriveCore& core, uint32_t nowMs);
  void send(bds::Channel ch, const uint8_t* data, size_t len) override;
  bool connected() const { return connected_; }
  uint16_t mtu() const { return mtu_; }
  uint32_t dropped() const { return dropped_; }

  // NimBLE callbacks
  void onConnect(NimBLEServer* s, ble_gap_conn_desc* desc) override;
  void onDisconnect(NimBLEServer* s, ble_gap_conn_desc* desc) override;
  void onMTUChange(uint16_t mtu, ble_gap_conn_desc* desc) override;
  void onWrite(NimBLECharacteristic* c, ble_gap_conn_desc* desc) override;
  uint32_t onPassKeyRequest() override;
  bool onConfirmPIN(uint32_t pin) override;
  void onAuthenticationComplete(ble_gap_conn_desc* desc) override;

 private:
  struct Item {
    uint8_t kind;  // 0 = кадър, 1 = свързване, 2 = прекъсване
    uint8_t ch;
    uint8_t len;
    uint8_t data[21];
  };
  void enqueue(const Item& it, bool front);

  QueueHandle_t queue_ = nullptr;
  NimBLEServer* server_ = nullptr;
  NimBLECharacteristic* drive_ = nullptr;
  NimBLECharacteristic* system_ = nullptr;
  NimBLECharacteristic* telemetry_ = nullptr;
  NimBLECharacteristic* config_ = nullptr;
  NimBLECharacteristic* devinfo_ = nullptr;
  NimBLECharacteristic* events_ = nullptr;
  volatile bool connected_ = false;
  volatile uint16_t mtu_ = 23;
  volatile uint32_t dropped_ = 0;
};
