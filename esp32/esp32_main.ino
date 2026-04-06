/*
 * Solar Lock – ESP32 Main Controller  (VPS edition)
 * ---------------------------------------------------
 * Hardware: ESP32 DevKit + sensor on SENSOR_PIN
 *   Sensor examples: vibration (SW-420), PIR (HC-SR501), reed switch.
 *   Wire: sensor OUT → SENSOR_PIN, VCC → 3.3V, GND → GND
 *
 * Flow:
 *   Sensor LOW  → POST "OK"  → stage = "strong"
 *   Sensor HIGH → POST "m"   → stage = "moderate"
 *                             → backend flags ESPCam to capture
 *                             → ESP32 polls /esp32/command every 2 s
 *                             → "HUMAN" → alarm  |  "CLEAR" → silent
 *
 * ── THINGS TO CHANGE ─────────────────────────────────────────────────────────
 *  1. WIFI_SSID / WIFI_PASS     → your WiFi
 *  2. BACKEND_HOST              → your VPS domain or IP  (e.g. "yourdomain.com")
 *  3. USER_ID                   → shown in Serial Monitor after first login
 *  4. DEVICE_SECRET             → must match DEVICE_SECRET in VPS .env
 *  5. SENSOR_PIN / ALARM_PIN    → adjust to your wiring
 * ─────────────────────────────────────────────────────────────────────────────
 */

#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>   // Library Manager → "ArduinoJson" by Benoit Blanchon

// ── USER CONFIG ───────────────────────────────────────────────────────────────
const char* WIFI_SSID     = "YOUR_WIFI_SSID";
const char* WIFI_PASS     = "YOUR_WIFI_PASSWORD";
const char* BACKEND_HOST  = "yourdomain.com";   // VPS domain or IP, no trailing slash
const int   USER_ID       = 1;
const char* DEVICE_SECRET = "solarlock123";
const int   SENSOR_PIN    = 34;
const int   ALARM_PIN     = 2;
const int   REPORT_MS     = 5000;   // how often to send OK (ms)
const int   POLL_MS       = 2000;   // how often to poll command after "m" (ms)
const int   MAX_POLLS     = 20;     // max polls = 20 × 2 s = 40 s timeout
// ─────────────────────────────────────────────────────────────────────────────

String urlStatus;
String urlCommand;

void connectWiFi() {
  Serial.print("Connecting to WiFi");
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
  Serial.println("\nWiFi connected: " + WiFi.localIP().toString());
}

void triggerAlarm() {
  Serial.println("!!! HUMAN DETECTED – alarm !!!");
  for (int i = 0; i < 10; i++) {
    digitalWrite(ALARM_PIN, HIGH); delay(150);
    digitalWrite(ALARM_PIN, LOW);  delay(150);
  }
}

// Returns the "command" field from /esp32/status response, or "" on error
String postStatus(const char* signal) {
  if (WiFi.status() != WL_CONNECTED) connectWiFi();

  HTTPClient http;
  http.begin(urlStatus);
  http.addHeader("Content-Type", "application/json");
  http.setTimeout(10000);

  StaticJsonDocument<128> doc;
  doc["signal"]        = signal;
  doc["user_id"]       = USER_ID;
  doc["device_secret"] = DEVICE_SECRET;
  String body;
  serializeJson(doc, body);

  Serial.printf("→ POST /esp32/status  signal=%s\n", signal);
  int code = http.POST(body);
  String result = "";

  if (code == 200) {
    String raw = http.getString();
    Serial.println("← " + raw);
    StaticJsonDocument<128> resp;
    if (deserializeJson(resp, raw) == DeserializationError::Ok)
      result = resp["command"].as<String>();
  } else {
    Serial.printf("   HTTP error: %d\n", code);
  }
  http.end();
  return result;
}

// Returns the "command" field from /esp32/command, or "" on error
String pollCommand() {
  if (WiFi.status() != WL_CONNECTED) connectWiFi();

  String url = urlCommand + "?user_id=" + USER_ID + "&device_secret=" + DEVICE_SECRET;
  HTTPClient http;
  http.begin(url);
  http.setTimeout(8000);

  int code = http.GET();
  String result = "";

  if (code == 200) {
    String raw = http.getString();
    StaticJsonDocument<128> resp;
    if (deserializeJson(resp, raw) == DeserializationError::Ok)
      result = resp["command"].as<String>();
    Serial.println("   command poll: " + result);
  }
  http.end();
  return result;
}

void setup() {
  Serial.begin(115200);
  pinMode(SENSOR_PIN, INPUT);
  pinMode(ALARM_PIN,  OUTPUT);
  digitalWrite(ALARM_PIN, LOW);

  urlStatus  = "http://" + String(BACKEND_HOST) + "/esp32/status";
  urlCommand = "http://" + String(BACKEND_HOST) + "/esp32/command";

  connectWiFi();
  Serial.println("ESP32 ready.");
}

void loop() {
  // ── Serial input mode (type "m" or "OK" in Serial Monitor) ──────────────
  if (Serial.available() > 0) {
    String input = Serial.readStringUntil('\n');
    input.trim();

    if (input == "m") {
      Serial.println("Manual: sending m");
      String cmd = postStatus("m");

      if (cmd == "WAIT") {
        Serial.println("Waiting for camera + CV result…");
        for (int i = 0; i < MAX_POLLS; i++) {
          delay(POLL_MS);
          String result = pollCommand();
          if (result == "HUMAN") { triggerAlarm(); break; }
          if (result == "CLEAR") { Serial.println("Clear – no human."); break; }
        }
      }

    } else if (input == "OK") {
      Serial.println("Manual: sending OK");
      postStatus("OK");

    } else {
      Serial.println("Unknown command. Type  OK  or  m");
    }

    return;  // skip sensor read this cycle
  }

  // ── Normal sensor mode ───────────────────────────────────────────────────
  bool triggered = (digitalRead(SENSOR_PIN) == HIGH);

  if (triggered) {
    String cmd = postStatus("m");

    if (cmd == "WAIT") {
      Serial.println("Waiting for camera + CV result…");
      for (int i = 0; i < MAX_POLLS; i++) {
        delay(POLL_MS);
        String result = pollCommand();
        if (result == "HUMAN") { triggerAlarm(); break; }
        if (result == "CLEAR") { Serial.println("Clear – no human."); break; }
      }
    }
  } else {
    postStatus("OK");
  }

  delay(REPORT_MS);
}
