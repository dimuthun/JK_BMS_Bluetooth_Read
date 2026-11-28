// JK BMS (JK-B1A24S15P and other JK02-protocol models) BLE reader for ESP32-S3
#include <Arduino.h>

#include "JkBmsBle.h"
#include "SheetUploader.h"
#include "config.h"

static JkBmsBle bms;

static const char *balanceActionStr(uint8_t a) {
  switch (a) {
    case 0: return "off";
    case 1: return "charging-balancer";
    case 2: return "discharging-balancer";
    default: return "?";
  }
}

static void printValues() {
  const jk::CellInfo &c = bms.cellInfo();
  if (!c.valid) {
    Serial.println(bms.connected() ? "[APP] Connected, waiting for data..." : "[APP] Not connected");
    return;
  }

  Serial.println();
  Serial.println("================ JK BMS ================");
  Serial.printf("Voltage      : %7.3f V\n", c.totalV);
  Serial.printf("Current      : %7.3f A  (%s)\n", c.currentA,
                c.currentA > 0.05f ? "charging" : c.currentA < -0.05f ? "discharging" : "idle");
  Serial.printf("Power        : %7.1f W\n", c.powerW);
  Serial.printf("SOC / SOH    : %u %% / %u %%\n", c.soc, c.soh);
  Serial.printf("Capacity     : %.2f / %.2f Ah   cycles %lu (%.1f Ah total)\n", c.remainAh, c.nominalAh,
                (unsigned long)c.cycles, c.cycleAh);
  Serial.printf("Temps        : T1 %.1f C  T2 %.1f C  MOS %.1f C\n", c.temp1, c.temp2, c.mosTemp);
  Serial.printf("MOSFETs      : charge %s  discharge %s  precharge %s\n", c.charging ? "ON" : "off",
                c.discharging ? "ON" : "off", c.precharging ? "ON" : "off");
  Serial.printf("Balancer     : %s  %s  %.3f A\n", c.balancing ? "ON" : "off", balanceActionStr(c.balanceAction),
                c.balanceCurrentA);
  Serial.printf("Cells (%2u)   : avg %.3f V  delta %.3f V  max #%u  min #%u\n", c.cellCount, c.avgCellV,
                c.deltaCellV, c.maxCellIdx, c.minCellIdx);
  for (uint8_t i = 0; i < c.cellCount; i++) {
    Serial.printf("  #%02u %.3f V (%.3f Ohm)%s", i + 1, c.cellV[i], c.cellR[i], (i % 4 == 3) ? "\n" : "  ");
  }
  if (c.cellCount % 4) Serial.println();
  Serial.printf("Alarms       : 0x%04X%s\n", c.alarms, c.alarms ? "  <-- ACTIVE" : "");
  uint32_t r = c.runtimeS;
  Serial.printf("Runtime      : %lud %02luh %02lum\n", (unsigned long)(r / 86400), (unsigned long)(r / 3600 % 24),
                (unsigned long)(r / 60 % 60));

  const jk::Settings &s = bms.settings();
  if (s.valid) {
    Serial.printf("Settings     : %lu cells, OVP %.3f V, UVP %.3f V, max chg %.1f A, max dis %.1f A, cap %.1f Ah\n",
                  (unsigned long)s.cellCount, s.cellOvp, s.cellUvp, s.maxChargeA, s.maxDischargeA,
                  s.nominalCapacityAh);
  }
  Serial.printf("Sheet upload : %lu ok, %lu failed, WiFi %s\n", (unsigned long)SheetUploader::okCount(),
                (unsigned long)SheetUploader::failCount(), SheetUploader::wifiConnected() ? "up" : "down");
  Serial.printf("Data age     : %lu ms   CRC errors: %lu\n", (unsigned long)(millis() - c.updatedMs),
                (unsigned long)bms.crcErrors());
}

void setup() {
  Serial.begin(115200);
  Serial.setTxTimeoutMs(0);  // never block when no USB host is reading the console
  uint32_t t0 = millis();
  while (!Serial && millis() - t0 < 3000) delay(10);  // wait for USB CDC
  Serial.println("\nJK BMS BLE reader (ESP32-S3)");

  bms.begin(JK_BMS_MAC, JK_BMS_NAME_PREFIX, static_cast<jk::Protocol>(JK_PROTOCOL_MODE));
  SheetUploader::begin(WIFI_SSID, WIFI_PASSWORD, GSHEET_SCRIPT_URL, GSHEET_TOKEN, UPLOAD_INTERVAL_MS);
}

void loop() {
  bms.loop();

  // Hand the newest reading to the uploader task once per second
  static uint32_t lastPublish = 0;
  if (millis() - lastPublish >= 1000) {
    lastPublish = millis();
    if (bms.cellInfo().valid) SheetUploader::publish(bms.cellInfo());
  }

  static uint32_t lastPrint = 0;
  if (millis() - lastPrint >= PRINT_INTERVAL_MS) {
    lastPrint = millis();
    printValues();
  }
  delay(10);
}
