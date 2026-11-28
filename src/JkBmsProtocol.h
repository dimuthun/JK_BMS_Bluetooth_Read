#pragma once
#include <Arduino.h>

// JK02 BLE protocol (JK-B1A24S15P, JK-B2A24S15P, JK-BD6A... "new" JK BMS)
//
// Service 0xFFE0, characteristic 0xFFE1 (notify + write).
// Requests  : 20 bytes  AA 55 90 EB <cmd> <len> <val LE x4> 00*9 <crc>
// Responses : 300 bytes 55 AA EB 90 <type> <counter> ... <crc> (arrive in BLE chunks)
//             crc = sum(bytes[0..n-2]) & 0xFF

namespace jk {

constexpr uint8_t CMD_CELL_INFO   = 0x96;
constexpr uint8_t CMD_DEVICE_INFO = 0x97;

constexpr uint8_t FRAME_SETTINGS    = 0x01;
constexpr uint8_t FRAME_CELL_INFO   = 0x02;
constexpr uint8_t FRAME_DEVICE_INFO = 0x03;

constexpr size_t FRAME_SIZE     = 300;
constexpr size_t MAX_FRAME_SIZE = 320;
constexpr uint8_t MAX_CELLS     = 32;

enum class Protocol : uint8_t { Unknown = 0, JK02_24S = 1, JK02_32S = 2 };

struct DeviceInfo {
  bool valid = false;
  String vendorId, hwVersion, swVersion, deviceName, mfgDate, serial;
  uint32_t uptimeS = 0;
  uint32_t powerOnCount = 0;
};

struct Settings {
  bool valid = false;
  uint32_t cellCount = 0;
  float cellUvp = 0, cellUvpr = 0, cellOvp = 0, cellOvpr = 0;
  float balanceTriggerV = 0, startBalanceV = 0;
  float maxChargeA = 0, maxDischargeA = 0, maxBalanceA = 0;
  float nominalCapacityAh = 0;
  bool chargeSwitch = false, dischargeSwitch = false, balancerSwitch = false;
};

struct CellInfo {
  bool valid = false;
  uint32_t updatedMs = 0;
  uint8_t cellCount = 0;            // from enabled-cells bitmask
  float cellV[MAX_CELLS] = {};
  float cellR[MAX_CELLS] = {};      // wire resistance (Ohm)
  float avgCellV = 0, deltaCellV = 0;
  uint8_t maxCellIdx = 0, minCellIdx = 0;   // 1-based
  float totalV = 0, currentA = 0, powerW = 0;
  float temp1 = 0, temp2 = 0, mosTemp = 0;
  uint16_t alarms = 0;
  float balanceCurrentA = 0;
  uint8_t balanceAction = 0;        // 0 off, 1 charging balancer, 2 discharging balancer
  uint8_t soc = 0, soh = 0;
  float remainAh = 0, nominalAh = 0, cycleAh = 0;
  uint32_t cycles = 0;
  uint32_t runtimeS = 0;
  bool charging = false, discharging = false, precharging = false, balancing = false;
};

uint8_t crc(const uint8_t *data, size_t len);
void buildCommand(uint8_t cmd, uint32_t value, uint8_t length, uint8_t out[20]);

// Accumulates BLE notification chunks into complete 300-byte frames.
class FrameAssembler {
 public:
  // Returns true when a complete, CRC-valid frame is available in out[].
  bool feed(const uint8_t *data, size_t len, uint8_t out[FRAME_SIZE]);
  uint32_t crcErrors = 0;

 private:
  uint8_t buf_[MAX_FRAME_SIZE];
  size_t len_ = 0;
};

Protocol protocolFromHwVersion(const String &hw);
bool decodeDeviceInfo(const uint8_t *f, DeviceInfo &out);
bool decodeSettings(const uint8_t *f, Settings &out);
bool decodeCellInfo(const uint8_t *f, Protocol proto, CellInfo &out);

}  // namespace jk
