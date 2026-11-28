#pragma once
#include <Arduino.h>

#include "JkBmsProtocol.h"

// Uploads BMS snapshots to a Google Sheet through a Google Apps Script web app.
// Runs in its own FreeRTOS task so WiFi/TLS never blocks the BLE loop.
namespace SheetUploader {

// Starts WiFi and the upload task. Does nothing if ssid or url is empty.
void begin(const char *ssid, const char *password, const char *scriptUrl, const char *token, uint32_t intervalMs);

// Hand over the latest decoded data (cheap; call as often as you like).
void publish(const jk::CellInfo &cells);

bool wifiConnected();
uint32_t okCount();
uint32_t failCount();

}  // namespace SheetUploader
