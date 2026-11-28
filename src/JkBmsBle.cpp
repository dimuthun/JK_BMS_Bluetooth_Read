#include "JkBmsBle.h"

#include "config.h"

static const NimBLEUUID SERVICE_UUID((uint16_t)0xFFE0);
static const NimBLEUUID CHAR_UUID((uint16_t)0xFFE1);

static constexpr uint32_t SCAN_TIME_MS = 10000;
static constexpr uint32_t BACKOFF_MS = 5000;
static constexpr uint32_t DEVICE_INFO_TIMEOUT_MS = 5000;

void JkBmsBle::begin(const char *mac, const char *namePrefix, jk::Protocol forced) {
  mac_ = mac;
  mac_.toLowerCase();
  namePrefix_ = namePrefix;
  forced_ = forced;
  protocol_ = forced;

  frameQueue_ = xQueueCreate(6, jk::FRAME_SIZE);

  NimBLEDevice::init("ESP32-JKBMS-Reader");
  NimBLEDevice::setPower(9);  // dBm, max range

  NimBLEScan *scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(this, false);
  scan->setActiveScan(true);  // needed to receive device names
  scan->setInterval(100);
  scan->setWindow(99);

  client_ = NimBLEDevice::createClient();
  client_->setClientCallbacks(this, false);
  client_->setConnectTimeout(10000);

  startScan();
}

// ---------------------------------------------------------------------------
// Scanning
// ---------------------------------------------------------------------------
void JkBmsBle::startScan() {
  targetFound_ = false;
  Serial.println(mac_.isEmpty() ? "[BLE] Scanning for JK BMS..." : ("[BLE] Scanning for " + mac_ + " ...").c_str());
  setState(State::Scanning);
  NimBLEDevice::getScan()->start(SCAN_TIME_MS, false, true);
}

void JkBmsBle::onResult(const NimBLEAdvertisedDevice *dev) {
  if (targetFound_) return;

  String addr = dev->getAddress().toString().c_str();
  String name = dev->getName().c_str();
  bool hasService = dev->isAdvertisingService(SERVICE_UUID);

  bool match;
  if (!mac_.isEmpty()) {
    match = addr.equalsIgnoreCase(mac_);
  } else {
    match = (!namePrefix_.isEmpty() && name.startsWith(namePrefix_)) || hasService;
    if (match || name.length())
      Serial.printf("[BLE]   found %s  rssi=%d  name='%s'%s\n", addr.c_str(), dev->getRSSI(), name.c_str(),
                    hasService ? "  [FFE0]" : "");
  }

  if (match) {
    Serial.printf("[BLE] Target: %s '%s'\n", addr.c_str(), name.c_str());
    target_ = dev->getAddress();
    targetFound_ = true;
    // NimBLE 2.x does not call onScanEnd() after stop(), so advance here
    setState(State::Connect);
    NimBLEDevice::getScan()->stop();
  }
}

void JkBmsBle::onScanEnd(const NimBLEScanResults &, int) {
  if (state_ != State::Scanning) return;
  if (targetFound_) setState(State::Connect);
  else {
    Serial.println("[BLE] BMS not found, retrying...");
    setState(State::Backoff);
  }
}

// ---------------------------------------------------------------------------
// Connection
// ---------------------------------------------------------------------------
void JkBmsBle::onConnect(NimBLEClient *client) {
  Serial.printf("[BLE] Connected to %s\n", client->getPeerAddress().toString().c_str());
  // Faster connection interval helps with the 300-byte bursts
  client->updateConnParams(12, 24, 0, 400);
}

void JkBmsBle::onDisconnect(NimBLEClient *, int reason) {
  Serial.printf("[BLE] Disconnected (reason %d)\n", reason);
  disconnected_ = true;
}

bool JkBmsBle::connectAndSubscribe() {
  Serial.println("[BLE] Connecting...");
  if (!client_->connect(target_)) {
    Serial.println("[BLE] Connect failed");
    return false;
  }

  NimBLERemoteService *svc = client_->getService(SERVICE_UUID);
  if (!svc) {
    Serial.println("[BLE] Service 0xFFE0 not found - is this a JK BMS?");
    client_->disconnect();
    return false;
  }
  chr_ = svc->getCharacteristic(CHAR_UUID);
  if (!chr_ || !chr_->canNotify()) {
    Serial.println("[BLE] Characteristic 0xFFE1 missing or not notifiable");
    client_->disconnect();
    return false;
  }

  using namespace std::placeholders;
  if (!chr_->subscribe(true, std::bind(&JkBmsBle::onNotify, this, _1, _2, _3, _4))) {
    Serial.println("[BLE] Subscribe failed");
    client_->disconnect();
    return false;
  }
  Serial.printf("[BLE] Subscribed (MTU %u)\n", client_->getMTU());
  return true;
}

bool JkBmsBle::sendCommand(uint8_t cmd) {
  if (!chr_ || !client_->isConnected()) return false;
  uint8_t frame[20];
  jk::buildCommand(cmd, 0, 0, frame);
  bool withResponse = !chr_->canWriteNoResponse();
  return chr_->writeValue(frame, sizeof(frame), withResponse);
}

// Runs in the NimBLE host task: only assemble here, decode in loop().
void JkBmsBle::onNotify(NimBLERemoteCharacteristic *, uint8_t *data, size_t len, bool) {
  static uint8_t frame[jk::FRAME_SIZE];
  if (assembler_.feed(data, len, frame)) xQueueSend(frameQueue_, frame, 0);
}

// ---------------------------------------------------------------------------
// Frame handling
// ---------------------------------------------------------------------------
void JkBmsBle::handleFrame(const uint8_t *f) {
#if DEBUG_RAW_FRAMES
  Serial.printf("[RAW] type 0x%02X:", f[4]);
  for (size_t i = 0; i < jk::FRAME_SIZE; i++) Serial.printf("%s%02X", (i % 32) ? " " : "\n  ", f[i]);
  Serial.println();
#endif

  switch (f[4]) {
    case jk::FRAME_DEVICE_INFO:
      jk::decodeDeviceInfo(f, devInfo_);
      Serial.printf("[BMS] Device: %s  HW %s  SW %s  SN %s  name '%s'\n", devInfo_.vendorId.c_str(),
                    devInfo_.hwVersion.c_str(), devInfo_.swVersion.c_str(), devInfo_.serial.c_str(),
                    devInfo_.deviceName.c_str());
      if (forced_ == jk::Protocol::Unknown) {
        jk::Protocol p = jk::protocolFromHwVersion(devInfo_.hwVersion);
        if (p != jk::Protocol::Unknown) protocol_ = p;
      }
      Serial.printf("[BMS] Using frame layout %s\n", protocol_ == jk::Protocol::JK02_32S ? "JK02_32S" : "JK02_24S");
      if (state_ == State::WaitDeviceInfo) {
        sendCommand(jk::CMD_CELL_INFO);
        lastCellRequestMs_ = millis();
        setState(State::Streaming);
      }
      break;

    case jk::FRAME_SETTINGS:
      jk::decodeSettings(f, settings_);
      break;

    case jk::FRAME_CELL_INFO:
      if (protocol_ == jk::Protocol::Unknown) protocol_ = jk::Protocol::JK02_32S;
      jk::decodeCellInfo(f, protocol_, cellInfo_);
      lastCellFrameMs_ = millis();
      break;

    default:
      Serial.printf("[BMS] Unknown frame type 0x%02X\n", f[4]);
  }
}

// ---------------------------------------------------------------------------
// Main state machine
// ---------------------------------------------------------------------------
void JkBmsBle::loop() {
  uint8_t frame[jk::FRAME_SIZE];
  while (frameQueue_ && xQueueReceive(frameQueue_, frame, 0) == pdTRUE) handleFrame(frame);

  if (disconnected_) {
    disconnected_ = false;
    chr_ = nullptr;
    cellInfo_.valid = false;
    if (state_ == State::WaitDeviceInfo || state_ == State::Streaming) setState(State::Backoff);
  }

  const uint32_t now = millis();
  switch (state_) {
    case State::Idle:
    case State::Scanning:
      break;

    case State::Connect:
      if (connectAndSubscribe()) {
        setState(State::WaitDeviceInfo);
        sendCommand(jk::CMD_DEVICE_INFO);
      } else {
        setState(State::Backoff);
      }
      break;

    case State::WaitDeviceInfo:
      // Some firmwares ignore 0x97 - fall back to cell info
      if (now - stateSince_ > DEVICE_INFO_TIMEOUT_MS) {
        Serial.println("[BMS] No device info, requesting cell info directly");
        if (protocol_ == jk::Protocol::Unknown) protocol_ = jk::Protocol::JK02_32S;
        sendCommand(jk::CMD_CELL_INFO);
        lastCellRequestMs_ = now;
        setState(State::Streaming);
      }
      break;

    case State::Streaming:
      // BMS normally pushes cell info continuously after one 0x96 request
      if (now - lastCellFrameMs_ > CELL_INFO_TIMEOUT_MS && now - lastCellRequestMs_ > CELL_INFO_TIMEOUT_MS) {
        Serial.println("[BMS] Cell info stale, re-requesting");
        sendCommand(jk::CMD_CELL_INFO);
        lastCellRequestMs_ = now;
      }
      break;

    case State::Backoff:
      if (client_->isConnected()) client_->disconnect();
      if (now - stateSince_ > BACKOFF_MS) startScan();
      break;
  }
}
