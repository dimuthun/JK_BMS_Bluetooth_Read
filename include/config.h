#pragma once

// ---------------------------------------------------------------------------
// User configuration
// ---------------------------------------------------------------------------

// MAC address of your BMS, e.g. "c8:47:80:12:34:56".
// Leave empty ("") to auto-discover the first device whose name starts with
// JK_BMS_NAME_PREFIX or that advertises the JK service UUID 0xFFE0.
// Discovered devices are listed on the serial monitor so you can copy the MAC.
#define JK_BMS_MAC ""

// Name prefix used for auto-discovery (JK BMS default names: "JK-B1A24S15P", "JK_B2A..." ...)
#define JK_BMS_NAME_PREFIX "JK"

// Frame layout:
//   0 = auto-detect from hardware version (HW >= 11 -> 32S layout, else 24S)
//   1 = force JK02_24S (hardware 6.x - 10.x)
//   2 = force JK02_32S (hardware 11.x and newer)
#define JK_PROTOCOL_MODE 0

// How often decoded values are printed to Serial (ms)
#define PRINT_INTERVAL_MS 2000

// If no cell-info frame arrives for this long, re-request it (ms)
#define CELL_INFO_TIMEOUT_MS 10000

// Print every received raw frame as hex (useful for debugging offsets)
#define DEBUG_RAW_FRAMES 0

// ---------------------------------------------------------------------------
// Google Sheets upload (WiFi credentials and script URL live in secrets.h)
// ---------------------------------------------------------------------------

// How often a row is appended to the Google Sheet (ms). Apps Script quotas allow
// roughly 20k requests/day, so keep this >= 10 s. 60 s = 1440 rows/day.
#define UPLOAD_INTERVAL_MS 60000

// Event uploads: a row is sent immediately (without waiting for the interval) when the
// reading differs from the last uploaded row by at least one of these amounts.
// Set a threshold to 0 to disable that trigger.
#define EVENT_CURRENT_DELTA_A 10.0f   // pack current jump (A)
#define EVENT_VOLTAGE_DELTA_V 2.0f    // pack voltage jump (V)
#define EVENT_SOC_DELTA       5       // SOC change (%)
#define EVENT_TEMP_DELTA_C    5.0f    // T1 / T2 / MOS temperature change (C)
#define EVENT_CELL_DELTA_V    0.05f   // change in cell spread (max - min, V)
// Alarm bitmask and charge/discharge MOSFET changes always trigger (set to 0 to disable)
#define EVENT_ON_STATE_CHANGE 1
// Minimum time between two uploads, so a flapping value can't flood the sheet (ms)
#define EVENT_MIN_GAP_MS 10000

#if __has_include("secrets.h")
#include "secrets.h"
#else
#warning "include/secrets.h not found - Google Sheets upload disabled"
#define WIFI_SSID ""
#define WIFI_PASSWORD ""
#define GSHEET_SCRIPT_URL ""
#define GSHEET_TOKEN ""
#endif
