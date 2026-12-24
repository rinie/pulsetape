// app/rf_server.cpp — see rf_server.h.

#if defined(ARDUINO_ARCH_ESP32)

#include "rf_server.h"
#include <Arduino.h>
#include <ArduinoJson.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_system.h>
#include "event_log.h"

static const char*  hostname       = "pulsetape";
static const char*  prefsNamespace = "wifi-provision";   // as in meterkast-proxy
static const size_t lineMaxLen     = 256;

static WebServer         server(80);
static EventLog          events;
static SemaphoreHandle_t eventsLock = nullptr;   // sink writes, HTTP task reads

static void handleScanRf() {
  const uint32_t since = strtoul(server.arg("since").c_str(), nullptr, 10);
  xSemaphoreTake(eventsLock, portMAX_DELAY);
  const std::string json = events.toJson(since, millis());
  xSemaphoreGive(eventsLock);
  server.send(200, "application/json", json.c_str());
}

// Why the board last started. The ESP32 cannot tell its reset button (or a
// reset over USB) from power being applied: both are "poweron".
static const char* resetReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:  return "poweron";
    case ESP_RST_SW:       return "software";
    case ESP_RST_PANIC:    return "panic";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:      return "watchdog";
    case ESP_RST_BROWNOUT: return "brownout";
    default:               return "unknown";
  }
}

static void handleStatus() {
  xSemaphoreTake(eventsLock, portMAX_DELAY);
  const uint32_t seq = events.lastSeq();
  xSemaphoreGive(eventsLock);
  char buf[200];
  snprintf(buf, sizeof(buf),
           "{\"app\":\"pulsetape\",\"built\":\"" __DATE__ " " __TIME__ "\",\"uptimeMs\":%lu,"
           "\"resetReason\":\"%s\",\"freeHeap\":%lu,\"wifiRssi\":%d,\"rfSeq\":%lu}",
           (unsigned long)millis(), resetReason(), (unsigned long)ESP.getFreeHeap(),
           (int)WiFi.RSSI(), (unsigned long)seq);
  server.send(200, "application/json", buf);
}

static void httpTask(void*) {
  bool started = false;
  bool wasUp   = false;
  uint32_t lastTry = millis();
  for (;;) {
    const bool up = WiFi.status() == WL_CONNECTED;
    if (up && !started) {
      started = true;
      if (MDNS.begin(hostname)) MDNS.addService("http", "tcp", 80);
      server.on("/scan/rf", HTTP_GET, handleScanRf);
      server.on("/status", HTTP_GET, handleStatus);
      server.begin();
    }
    if (up != wasUp) {
      wasUp = up;
      if (up) Serial.printf("WiFi up: http://%s/scan/rf\n", WiFi.localIP().toString().c_str());
      else Serial.println("WiFi down, reconnecting");
    }
    // The core gives up after some failures, e.g. a router that boots slower than us.
    if (up) lastTry = millis();
    else if (millis() - lastTry > 30000) {
      lastTry = millis();
      WiFi.reconnect();
    }
    if (started) server.handleClient();
    vTaskDelay(pdMS_TO_TICKS(up ? 5 : 200));
  }
}

void rfServerBegin() {
  Serial.printf("Last reset: %s\n", resetReason());
  eventsLock = xSemaphoreCreateMutex();

  Preferences prefs;
  prefs.begin(prefsNamespace, true);
  const String ssid     = prefs.getString("ssid", "");
  const String password = prefs.getString("password", "");
  prefs.end();
  if (ssid.isEmpty()) {
    Serial.println("WiFi: not set up. Send wifi:{\"ssid\":\"...\",\"password\":\"...\"}");
    return;
  }

  WiFi.persistent(false);   // Preferences is the only copy
  WiFi.mode(WIFI_STA);
  WiFi.setSleep(false);   // on by default; makes replies slower, and there is no battery to save
  events.begin(esp_random());   // after the radio is on: a true random number
  WiFi.setHostname(hostname);
  WiFi.setAutoReconnect(true);
  WiFi.begin(ssid.c_str(), password.isEmpty() ? nullptr : password.c_str());
  Serial.println("WiFi: connecting");
  xTaskCreatePinnedToCore(httpTask, "http", 8192, nullptr, 1, nullptr, 0);   // loop() is on core 1
}

void rfServerAdd(const RawTelegram& t) {
  DecodedSwitch decoded;
  if (!decodeSwitch(t, decoded)) return;
  const uint32_t agoMs = (micros() - t.timestampUs) / 1000;   // the repeat window has passed
  xSemaphoreTake(eventsLock, portMAX_DELAY);
  events.add(decoded, t.repeatCount, millis() - agoMs);
  xSemaphoreGive(eventsLock);
}

// Replies never repeat the credentials: serial logs get shared.
static void handleLine(const String& line) {
  if (!line.startsWith("wifi:")) return;
  const String arg = line.substring(5);

  Preferences prefs;
  if (arg == "clear") {
    prefs.begin(prefsNamespace, false);
    prefs.clear();
    prefs.end();
    Serial.println("WiFi: credentials removed, rebooting");
  }
  else {
    JsonDocument doc;
    const bool bad = (bool)deserializeJson(doc, arg);
    const char* ssid = doc["ssid"] | "";
    if (bad || !*ssid) {
      Serial.println("WiFi: expected wifi:{\"ssid\":\"...\",\"password\":\"...\"}");
      return;
    }
    prefs.begin(prefsNamespace, false);
    prefs.putString("ssid", ssid);
    prefs.putString("password", doc["password"] | "");
    prefs.end();
    Serial.println("WiFi: credentials saved, rebooting");
  }
  Serial.flush();
  ESP.restart();
}

void rfServerSerialLoop() {
  static String line;
  while (Serial.available()) {
    const char c = (char)Serial.read();
    if (c == '\n' || c == '\r') {
      line.trim();
      if (line.length() > 0) handleLine(line);
      line = "";
    }
    else {
      line += c;
      if (line.length() > lineMaxLen) line = "";   // noise without a newline
    }
  }
}

#endif // ARDUINO_ARCH_ESP32
