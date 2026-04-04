/*
 * Solar Lock – ESP32 Main Controller
 * -----------------------------------
 * Hardware: ESP32 DevKit + sensor on SENSOR_PIN
 *   - Use a vibration sensor (SW-420), PIR (HC-SR501), or reed switch.
 *   - Wire: sensor OUT → SENSOR_PIN, sensor VCC → 3.3V, sensor GND → GND
 *
 * What it does:
 *   - Every REPORT_INTERVAL ms reads the sensor.
 *   - Sensor LOW (no trigger) → sends "OK"  → backend sets stage = "strong"
 *   - Sensor HIGH (triggered) → sends "m"   → backend triggers ESPCam + CV
 *       backend replies "HUMAN" → stage = "risk"   + LED alarm
 *       backend replies "CLEAR" → stage = "moderate"
 *
 * ── THINGS TO CHANGE ─────────────────────────────────────────────────────────
 *  1. WIFI_SSID / WIFI_PASS   → your WiFi network
 *  2. BACKEND_IP              → IP of PC running the FastAPI server (e.g. 192.168.1.50)
 *  3. USER_ID                 → your account's user_id (1 for first registered user)
 *  4. DEVICE_SECRET           → must match DEVICE_SECRET in backend .env
 *  5. SENSOR_PIN              → GPIO connected to your sensor
 *  6. ALARM_PIN               → GPIO connected to LED / buzzer for alarm
 * ─────────────────────────────────────────────────────────────────────────────
 */

#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>   // Install via Library Manager: "ArduinoJson" by Benoit Blanchon

// ── USER CONFIG ───────────────────────────────────────────────────────────────
const char* WIFI_SSID      = "YOUR_WIFI_SSID";
const char* WIFI_PASS      = "YOUR_WIFI_PASSWORD";
const char* BACKEND_IP     = "192.168.1.50";    // PC running uvicorn
const int   BACKEND_PORT   = 8000;
const int   USER_ID        = 1;
const char* DEVICE_SECRET  = "solarlock123";    // must match .env DEVICE_SECRET
const int   SENSOR_PIN     = 34;               // sensor digital output pin
const int   ALARM_PIN      = 2;                // onboard LED or external buzzer
const int   REPORT_INTERVAL = 5000;            // ms between reports
// ─────────────────────────────────────────────────────────────────────────────

String backendUrl;

void connectWiFi() {
  Serial.print("Connecting to WiFi");
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  Serial.print("WiFi connected. IP: ");
  Serial.println(WiFi.localIP());
}

void triggerAlarm() {
  Serial.println("!!! HUMAN DETECTED – activating alarm !!!");
  for (int i = 0; i < 10; i++) {
    digitalWrite(ALARM_PIN, HIGH);
    delay(150);
    digitalWrite(ALARM_PIN, LOW);
    delay(150);
  }
}

void sendStatus(const char* signal) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi lost – reconnecting…");
    connectWiFi();
  }

  HTTPClient http;
  http.begin(backendUrl);
  http.addHeader("Content-Type", "application/json");
  http.setTimeout(15000);   // 15 s – allow time for ESPCam + CV when signal="m"

  // Build JSON body
  StaticJsonDocument<128> doc;
  doc["signal"]        = signal;
  doc["user_id"]       = USER_ID;
  doc["device_secret"] = DEVICE_SECRET;
  String body;
  serializeJson(doc, body);

  Serial.printf("→ POST /esp32/status  signal=%s\n", signal);
  int httpCode = http.POST(body);

  if (httpCode == 200) {
    String raw = http.getString();
    Serial.println("← " + raw);

    StaticJsonDocument<128> resp;
    if (deserializeJson(resp, raw) == DeserializationError::Ok) {
      const char* command = resp["command"] | "NONE";
      const char* stage   = resp["stage"]   | "unknown";
      Serial.printf("   command=%s  stage=%s\n", command, stage);

      if (strcmp(command, "HUMAN") == 0) {
        triggerAlarm();
      }
    }
  } else {
    Serial.printf("HTTP error: %d\n", httpCode);
  }

  http.end();
}

void setup() {
  Serial.begin(115200);
  pinMode(SENSOR_PIN, INPUT);
  pinMode(ALARM_PIN,  OUTPUT);
  digitalWrite(ALARM_PIN, LOW);

  backendUrl = "http://" + String(BACKEND_IP) + ":" + String(BACKEND_PORT) + "/esp32/status";

  connectWiFi();
  Serial.println("ESP32 ready. Backend: " + backendUrl);
}

void loop() {
  int sensorTriggered = digitalRead(SENSOR_PIN);

  if (sensorTriggered == HIGH) {
    sendStatus("m");   // Motion / tamper detected → Moderate + camera check
  } else {
    sendStatus("OK");  // All clear → Strong
  }

  delay(REPORT_INTERVAL);
}
