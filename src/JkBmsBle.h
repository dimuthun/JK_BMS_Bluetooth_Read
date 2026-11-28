#pragma once
#include <NimBLEDevice.h>

#include "JkBmsProtocol.h"

// BLE client for JK BMS (JK02 protocol). Call begin() once and loop() often.
class JkBmsBle : public NimBLEScanCallbacks, public NimBLEClientCallbacks {
 public:
  void begin(const char *mac, const char *namePrefix, jk::Protocol forced);
  void loop();

  bool connected() const { return state_ == State::Streaming || state_ == State::WaitDeviceInfo; }
  jk::Protocol protocol() const { return protocol_; }
  const jk::DeviceInfo &deviceInfo() const { return devInfo_; }
  const jk::Settings &settings() const { return settings_; }
  const jk::CellInfo &cellInfo() const { return cellInfo_; }
  uint32_t crcErrors() const { return assembler_.crcErrors; }

 private:
  enum class State { Idle, Scanning, Connect, WaitDeviceInfo, Streaming, Backoff };

  // NimBLEScanCallbacks
  void onResult(const NimBLEAdvertisedDevice *dev) override;
  void onScanEnd(const NimBLEScanResults &results, int reason) override;
  // NimBLEClientCallbacks
  void onConnect(NimBLEClient *client) override;
  void onDisconnect(NimBLEClient *client, int reason) override;

  void startScan();
  bool connectAndSubscribe();
  bool sendCommand(uint8_t cmd);
  void handleFrame(const uint8_t *frame);
  void onNotify(NimBLERemoteCharacteristic *chr, uint8_t *data, size_t len, bool isNotify);

  String mac_, namePrefix_;
  jk::Protocol forced_ = jk::Protocol::Unknown;
  jk::Protocol protocol_ = jk::Protocol::Unknown;

  volatile State state_ = State::Idle;
  uint32_t stateSince_ = 0;
  uint32_t lastCellFrameMs_ = 0;
  uint32_t lastCellRequestMs_ = 0;

  NimBLEAddress target_;
  volatile bool targetFound_ = false;
  volatile bool disconnected_ = false;
  NimBLEClient *client_ = nullptr;
  NimBLERemoteCharacteristic *chr_ = nullptr;

  jk::FrameAssembler assembler_;     // only touched from the BLE host task
  QueueHandle_t frameQueue_ = nullptr;

  jk::DeviceInfo devInfo_;
  jk::Settings settings_;
  jk::CellInfo cellInfo_;

  void setState(State s) {
    state_ = s;
    stateSince_ = millis();
  }
};
