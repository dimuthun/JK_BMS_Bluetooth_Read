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
