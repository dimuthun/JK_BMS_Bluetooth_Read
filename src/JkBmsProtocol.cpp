#include "JkBmsProtocol.h"

#include <string.h>

namespace jk {

static inline uint16_t u16(const uint8_t *f, size_t i) { return uint16_t(f[i]) | (uint16_t(f[i + 1]) << 8); }
static inline int16_t s16(const uint8_t *f, size_t i) { return int16_t(u16(f, i)); }
static inline uint32_t u32(const uint8_t *f, size_t i) { return uint32_t(u16(f, i)) | (uint32_t(u16(f, i + 2)) << 16); }
static inline int32_t s32(const uint8_t *f, size_t i) { return int32_t(u32(f, i)); }

static String str(const uint8_t *f, size_t i, size_t maxLen) {
  String s;
  for (size_t k = 0; k < maxLen && f[i + k] != 0; k++) {
    char c = char(f[i + k]);
    s += (c >= 32 && c < 127) ? c : '?';
  }
  s.trim();
  return s;
}

uint8_t crc(const uint8_t *data, size_t len) {
  uint8_t c = 0;
  for (size_t i = 0; i < len; i++) c += data[i];
  return c;
}

void buildCommand(uint8_t cmd, uint32_t value, uint8_t length, uint8_t out[20]) {
  memset(out, 0, 20);
  out[0] = 0xAA;
  out[1] = 0x55;
  out[2] = 0x90;
  out[3] = 0xEB;
  out[4] = cmd;
  out[5] = length;
  out[6] = value & 0xFF;
  out[7] = (value >> 8) & 0xFF;
  out[8] = (value >> 16) & 0xFF;
  out[9] = (value >> 24) & 0xFF;
  out[19] = crc(out, 19);
}

// ---------------------------------------------------------------------------
bool FrameAssembler::feed(const uint8_t *data, size_t len, uint8_t out[FRAME_SIZE]) {
  // Every new frame begins with the preamble -> restart buffer
  if (len >= 4 && data[0] == 0x55 && data[1] == 0xAA && data[2] == 0xEB && data[3] == 0x90) len_ = 0;

  if (len_ + len > MAX_FRAME_SIZE) {  // garbage / overflow
    len_ = 0;
    return false;
  }
  memcpy(buf_ + len_, data, len);
  len_ += len;

  if (len_ < FRAME_SIZE) return false;

  bool ok = buf_[0] == 0x55 && buf_[1] == 0xAA && crc(buf_, FRAME_SIZE - 1) == buf_[FRAME_SIZE - 1];
  if (ok) memcpy(out, buf_, FRAME_SIZE);
  else crcErrors++;
  len_ = 0;
  return ok;
}

// ---------------------------------------------------------------------------
Protocol protocolFromHwVersion(const String &hw) {
  // e.g. "10.XW", "11.XW", "V11.XA"
  for (size_t i = 0; i < hw.length(); i++) {
    if (isDigit(hw[i])) {
      int major = hw.substring(i).toInt();
      return major >= 11 ? Protocol::JK02_32S : Protocol::JK02_24S;
    }
  }
  return Protocol::Unknown;
}

bool decodeDeviceInfo(const uint8_t *f, DeviceInfo &o) {
  if (f[4] != FRAME_DEVICE_INFO) return false;
  o.vendorId     = str(f, 6, 16);
  o.hwVersion    = str(f, 22, 8);
  o.swVersion    = str(f, 30, 8);
  o.uptimeS      = u32(f, 38);
  o.powerOnCount = u32(f, 42);
  o.deviceName   = str(f, 46, 16);
  o.mfgDate      = str(f, 78, 8);
  o.serial       = str(f, 86, 11);
  o.valid = true;
  return true;
}

bool decodeSettings(const uint8_t *f, Settings &o) {
  if (f[4] != FRAME_SETTINGS) return false;
  o.cellUvp           = u32(f, 10) * 0.001f;
  o.cellUvpr          = u32(f, 14) * 0.001f;
  o.cellOvp           = u32(f, 18) * 0.001f;
  o.cellOvpr          = u32(f, 22) * 0.001f;
  o.balanceTriggerV   = u32(f, 26) * 0.001f;
  o.maxChargeA        = u32(f, 50) * 0.001f;
  o.maxDischargeA     = u32(f, 62) * 0.001f;
  o.maxBalanceA       = u32(f, 78) * 0.001f;
  o.cellCount         = u32(f, 114);
  o.chargeSwitch      = f[118] != 0;
  o.dischargeSwitch   = f[122] != 0;
  o.balancerSwitch    = f[126] != 0;
  o.nominalCapacityAh = u32(f, 130) * 0.001f;
  o.startBalanceV     = u32(f, 138) * 0.001f;
  o.valid = true;
  return true;
}

bool decodeCellInfo(const uint8_t *f, Protocol proto, CellInfo &o) {
  if (f[4] != FRAME_CELL_INFO) return false;

  const bool is32 = proto == Protocol::JK02_32S;
  const size_t ofs = is32 ? 16 : 0;        // 32S frames hold 8 extra cells (16 bytes) up front
  const size_t ofs2 = ofs * 2;              // fields after the resistance block shift by 32 (16 more resistance bytes)
  const uint8_t slots = is32 ? 32 : 24;

  // 6..: cell voltages (mV), then enabled-cells bitmask
  uint32_t mask = u32(f, 54 + ofs);
  o.cellCount = 0;
  for (uint8_t i = 0; i < slots && i < MAX_CELLS; i++) {
    if (mask & (1UL << i)) o.cellCount = i + 1;
    o.cellV[i] = u16(f, 6 + i * 2) * 0.001f;
    o.cellR[i] = u16(f, 64 + ofs + i * 2) * 0.001f;
  }

  o.avgCellV   = u16(f, 58 + ofs) * 0.001f;
  o.deltaCellV = u16(f, 60 + ofs) * 0.001f;
  o.maxCellIdx = f[62 + ofs] + 1;
  o.minCellIdx = f[63 + ofs] + 1;

  o.totalV   = u32(f, 118 + ofs2) * 0.001f;
  o.currentA = s32(f, 126 + ofs2) * 0.001f;
  o.powerW   = o.totalV * o.currentA;

  o.temp1 = s16(f, 130 + ofs2) * 0.1f;
  o.temp2 = s16(f, 132 + ofs2) * 0.1f;
  if (is32) {
    o.mosTemp = s16(f, 112 + ofs) * 0.1f;
    o.alarms  = (uint16_t(f[134 + ofs2]) << 8) | f[135 + ofs2];
  } else {
    o.mosTemp = s16(f, 134 + ofs2) * 0.1f;
    o.alarms  = (uint16_t(f[136 + ofs2]) << 8) | f[137 + ofs2];
  }

  o.balanceCurrentA = s16(f, 138 + ofs2) * 0.001f;
  o.balanceAction   = f[140 + ofs2];
  o.soc             = f[141 + ofs2];
  o.remainAh        = u32(f, 142 + ofs2) * 0.001f;
  o.nominalAh       = u32(f, 146 + ofs2) * 0.001f;
  o.cycles          = u32(f, 150 + ofs2);
  o.cycleAh         = u32(f, 154 + ofs2) * 0.001f;
  o.soh             = f[158 + ofs2];
  o.runtimeS        = u32(f, 162 + ofs2);
  o.charging        = f[166 + ofs2] != 0;
  o.discharging     = f[167 + ofs2] != 0;
  o.precharging     = f[168 + ofs2] != 0;
  o.balancing       = f[169 + ofs2] != 0;

  o.updatedMs = millis();
  o.valid = true;
  return true;
}

}  // namespace jk
