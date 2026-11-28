#include "SheetUploader.h"

#include <HTTPClient.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>

namespace SheetUploader {

static constexpr uint32_t MAX_DATA_AGE_MS = 30000;   // don't upload stale readings
static constexpr uint32_t WIFI_RETRY_MS = 15000;
static constexpr uint16_t HTTP_TIMEOUT_MS = 15000;

static String ssid_, password_, url_, token_;
static uint32_t intervalMs_ = 60000;
static QueueHandle_t latest_ = nullptr;   // length-1 mailbox holding the newest CellInfo

static void ensureWifi() {
  if (WiFi.status() == WL_CONNECTED) return;
  static uint32_t lastAttempt = 0;
  if (lastAttempt && millis() - lastAttempt < WIFI_RETRY_MS) return;
  lastAttempt = millis();
  Serial.printf("[WIFI] Connecting to '%s'...\n", ssid_.c_str());
  WiFi.disconnect();
  WiFi.begin(ssid_.c_str(), password_.c_str());
}

static String buildJson(const jk::CellInfo &c) {
  String j;
  j.reserve(900);
  char buf[96];
  auto addF = [&](const char *k, float v, int dec) {
    snprintf(buf, sizeof(buf), "\"%s\":%.*f,", k, dec, v);
    j += buf;
  };
  auto addU = [&](const char *k, unsigned long v) {
    snprintf(buf, sizeof(buf), "\"%s\":%lu,", k, v);
    j += buf;
  };

  j += "{\"token\":\"";
  j += token_;
  j += "\",";
  addF("voltage", c.totalV, 3);
  addF("current", c.currentA, 3);
  addF("power", c.powerW, 1);
  addU("soc", c.soc);
  addU("soh", c.soh);
  addF("remain_ah", c.remainAh, 2);
  addF("nominal_ah", c.nominalAh, 2);
  addU("cycles", c.cycles);
  addF("cycle_ah", c.cycleAh, 1);
  addF("temp1", c.temp1, 1);
  addF("temp2", c.temp2, 1);
  addF("mos_temp", c.mosTemp, 1);
  addU("charging", c.charging);
  addU("discharging", c.discharging);
  addU("balancing", c.balancing);
  addF("balance_current", c.balanceCurrentA, 3);
  addU("alarms", c.alarms);
  addF("avg_cell", c.avgCellV, 3);
  addF("delta_cell", c.deltaCellV, 3);
  addU("min_cell", c.minCellIdx);
  addU("max_cell", c.maxCellIdx);
  addU("runtime_s", c.runtimeS);
  j += "\"cells\":[";
  for (uint8_t i = 0; i < c.cellCount; i++) {
    snprintf(buf, sizeof(buf), "%s%.3f", i ? "," : "", c.cellV[i]);
    j += buf;
  }
  j += "]}";
  return j;
}

static bool upload(const jk::CellInfo &c) {
  WiFiClientSecure client;
  client.setInsecure();   // no CA pinning: Google rotates certificates; data is not sensitive

  // Apps Script runs doPost() on the POST, then answers 302 -> script.googleusercontent.com,
  // where the result can be fetched with a plain GET. HTTPClient's built-in redirect carries
  // the POST headers over and Google rejects that with 400, so follow the redirect manually.
  HTTPClient http;
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  http.setTimeout(HTTP_TIMEOUT_MS);
  if (!http.begin(client, url_)) {
    Serial.println("[SHEET] Bad script URL");
    return false;
  }
  http.addHeader("Content-Type", "application/json");
  const char *keep[] = {"Location"};
  http.collectHeaders(keep, 1);

  String body = buildJson(c);
  int code = http.POST(body);
  String resp;
  if (code == 302 || code == 303) {
    String location = http.header("Location");
    http.end();
    HTTPClient get;
    get.setTimeout(HTTP_TIMEOUT_MS);
    if (location.length() && get.begin(client, location)) {
      code = get.GET();
      resp = code > 0 ? get.getString() : get.errorToString(code);
      get.end();
    } else {
      resp = "redirect without Location";
    }
  } else {
    resp = code > 0 ? http.getString() : http.errorToString(code);
    http.end();
  }

  resp.trim();
  if (resp.length() > 120) resp = resp.substring(0, 120) + "...";
  bool ok = code == 200 && resp.indexOf("\"ok\"") >= 0;
  Serial.printf("[SHEET] Upload %s (HTTP %d) %s\n", ok ? "OK" : "FAILED", code, resp.c_str());
  return ok;
}

static void task(void *) {
  uint32_t lastUpload = 0;
  bool first = true;
  for (;;) {
    ensureWifi();

    if (WiFi.status() == WL_CONNECTED && (first || millis() - lastUpload >= intervalMs_)) {
      jk::CellInfo c;
      if (xQueuePeek(latest_, &c, 0) == pdTRUE && c.valid && millis() - c.updatedMs < MAX_DATA_AGE_MS) {
        upload(c);
        lastUpload = millis();
        first = false;
      }
      // else: no fresh BMS data yet - try again shortly without resetting the timer
    }
    vTaskDelay(pdMS_TO_TICKS(500));
  }
}

void begin(const char *ssid, const char *password, const char *scriptUrl, const char *token, uint32_t intervalMs) {
  if (!ssid || !*ssid || !scriptUrl || !*scriptUrl) {
    Serial.println("[SHEET] WiFi SSID or script URL not set - Google Sheets upload disabled");
    return;
  }
  ssid_ = ssid;
  password_ = password ? password : "";
  url_ = scriptUrl;
  token_ = token ? token : "";
  intervalMs_ = intervalMs;

  latest_ = xQueueCreate(1, sizeof(jk::CellInfo));

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  // Modem sleep must stay enabled (default) for WiFi/BLE coexistence.

  WiFi.onEvent([](WiFiEvent_t, WiFiEventInfo_t) {
    Serial.printf("[WIFI] Connected, IP %s\n", WiFi.localIP().toString().c_str());
  }, ARDUINO_EVENT_WIFI_STA_GOT_IP);

  Serial.printf("[SHEET] Uploading every %lu s\n", (unsigned long)(intervalMs_ / 1000));
  xTaskCreatePinnedToCore(task, "sheet", 12288, nullptr, 1, nullptr, 1);
}

void publish(const jk::CellInfo &cells) {
  if (latest_) xQueueOverwrite(latest_, &cells);
}

bool wifiConnected() { return WiFi.status() == WL_CONNECTED; }

}  // namespace SheetUploader
