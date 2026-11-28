#pragma once

// Fill in your values locally. Keep them out of git with:
//   git update-index --skip-worktree include/secrets.h

// WiFi network (2.4 GHz only - the ESP32 cannot use 5 GHz)
#define WIFI_SSID     ""
#define WIFI_PASSWORD ""

// Google Apps Script web app URL ("Deploy > New deployment > Web app"), ends in /exec
#define GSHEET_SCRIPT_URL ""

// Shared secret checked by the Apps Script (must match TOKEN in google_apps_script/Code.gs).
// Leave both empty to disable the check.
#define GSHEET_TOKEN ""
