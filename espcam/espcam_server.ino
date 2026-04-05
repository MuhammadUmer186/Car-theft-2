/*
 * Solar Lock – ESPCam Client  (VPS edition)
 * ------------------------------------------
 * Hardware: AI-Thinker ESP32-CAM (OV2640)
 *
 * Flow:
 *   1. Polls GET  /espcam/check   every 2 s
 *   2. When backend replies "CAPTURE", takes a JPEG photo
 *   3. POSTs raw JPEG bytes to POST /espcam/upload
 *   4. Backend runs YOLOv8, updates stage, notifies ESP32
 *
 * ── THINGS TO CHANGE ─────────────────────────────────────────────────────────
 *  1. WIFI_SSID / WIFI_PASS   → your WiFi
 *  2. BACKEND_HOST            → your VPS domain or IP (same as ESP32)
 *  3. USER_ID                 → same as ESP32
 *  4. DEVICE_SECRET           → same as ESP32 and VPS .env
 *
 * ── ARDUINO IDE SETUP ────────────────────────────────────────────────────────
 *  Board     : AI Thinker ESP32-CAM
 *  Partition : Huge APP (3MB No OTA)
 *  Board URL : https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json
 * ─────────────────────────────────────────────────────────────────────────────
 */

#include "esp_camera.h"
#include <WiFi.h>
#include <HTTPClient.h>

// ── USER CONFIG ───────────────────────────────────────────────────────────────
const char* WIFI_SSID     = "YOUR_WIFI_SSID";
const char* WIFI_PASS     = "YOUR_WIFI_PASSWORD";
const char* BACKEND_HOST  = "yourdomain.com";   // VPS domain or IP
const int   USER_ID       = 1;
const char* DEVICE_SECRET = "solarlock123";
const int   POLL_MS       = 2000;   // how often to poll /espcam/check
// ─────────────────────────────────────────────────────────────────────────────

// AI-Thinker ESP32-CAM pin map
#define PWDN_GPIO_NUM   32
#define RESET_GPIO_NUM  -1
#define XCLK_GPIO_NUM    0
#define SIOD_GPIO_NUM   26
#define SIOC_GPIO_NUM   27
#define Y9_GPIO_NUM     35
#define Y8_GPIO_NUM     34
#define Y7_GPIO_NUM     39
#define Y6_GPIO_NUM     36
#define Y5_GPIO_NUM     21
#define Y4_GPIO_NUM     19
#define Y3_GPIO_NUM     18
#define Y2_GPIO_NUM      5
#define VSYNC_GPIO_NUM  25
#define HREF_GPIO_NUM   23
#define PCLK_GPIO_NUM   22

String urlCheck;
String urlUpload;

// ── Camera init ───────────────────────────────────────────────────────────────
bool initCamera() {
  camera_config_t config;
  config.ledc_channel  = LEDC_CHANNEL_0;
  config.ledc_timer    = LEDC_TIMER_0;
  config.pin_d0        = Y2_GPIO_NUM;
  config.pin_d1        = Y3_GPIO_NUM;
  config.pin_d2        = Y4_GPIO_NUM;
  config.pin_d3        = Y5_GPIO_NUM;
  config.pin_d4        = Y6_GPIO_NUM;
  config.pin_d5        = Y7_GPIO_NUM;
  config.pin_d6        = Y8_GPIO_NUM;
  config.pin_d7        = Y9_GPIO_NUM;
  config.pin_xclk      = XCLK_GPIO_NUM;
  config.pin_pclk      = PCLK_GPIO_NUM;
  config.pin_vsync     = VSYNC_GPIO_NUM;
  config.pin_href      = HREF_GPIO_NUM;
  config.pin_sscb_sda  = SIOD_GPIO_NUM;
  config.pin_sscb_scl  = SIOC_GPIO_NUM;
  config.pin_pwdn      = PWDN_GPIO_NUM;
  config.pin_reset     = RESET_GPIO_NUM;
  config.xclk_freq_hz  = 20000000;
  config.pixel_format  = PIXFORMAT_JPEG;

  if (psramFound()) {
    config.frame_size   = FRAMESIZE_VGA;   // 640×480
    config.jpeg_quality = 10;
    config.fb_count     = 2;
  } else {
    config.frame_size   = FRAMESIZE_QVGA;  // 320×240
    config.jpeg_quality = 12;
    config.fb_count     = 1;
  }

  if (esp_camera_init(&config) != ESP_OK) {
    Serial.println("Camera init failed");
    return false;
  }

  sensor_t* s = esp_camera_sensor_get();
  s->set_brightness(s, 0);
  s->set_contrast(s, 0);
  s->set_saturation(s, 0);
  s->set_whitebal(s, 1);
  return true;
}

// ── WiFi ──────────────────────────────────────────────────────────────────────
void connectWiFi() {
  Serial.print("Connecting to WiFi");
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) { delay(500); Serial.print("."); }
  Serial.println("\nWiFi connected: " + WiFi.localIP().toString());
}

// ── Poll backend for capture command ─────────────────────────────────────────
// Returns true if backend wants a capture
bool checkForCapture() {
  if (WiFi.status() != WL_CONNECTED) connectWiFi();

  String url = urlCheck + "?user_id=" + USER_ID + "&device_secret=" + DEVICE_SECRET;
  HTTPClient http;
  http.begin(url);
  http.setTimeout(8000);

  int code = http.GET();
  bool doCapture = false;

  if (code == 200) {
    String body = http.getString();
    // Simple string check – avoids pulling in ArduinoJson
    doCapture = (body.indexOf("CAPTURE") >= 0);
    if (doCapture) Serial.println("← CAPTURE command received");
  } else {
    Serial.printf("   /espcam/check error: %d\n", code);
  }

  http.end();
  return doCapture;
}

// ── Capture and upload ────────────────────────────────────────────────────────
void captureAndUpload() {
  Serial.println("Taking photo…");

  // Discard first frame – sensor may need a moment to adjust exposure
  camera_fb_t* fb = esp_camera_fb_get();
  if (fb) esp_camera_fb_return(fb);
  delay(200);

  fb = esp_camera_fb_get();
  if (!fb) {
    Serial.println("Capture failed");
    return;
  }

  Serial.printf("Photo: %u bytes – uploading…\n", fb->len);

  if (WiFi.status() != WL_CONNECTED) connectWiFi();

  String url = urlUpload + "?user_id=" + USER_ID + "&device_secret=" + DEVICE_SECRET;
  HTTPClient http;
  http.begin(url);
  http.addHeader("Content-Type", "image/jpeg");
  http.setTimeout(30000);   // CV on VPS may take a few seconds

  int code = http.POST(fb->buf, fb->len);
  esp_camera_fb_return(fb);

  if (code == 200) {
    String resp = http.getString();
    Serial.println("← upload response: " + resp);
    // Response contains "HUMAN" or "CLEAR" – informational only here.
    // ESP32 will read the command via /esp32/command independently.
  } else {
    Serial.printf("   /espcam/upload error: %d\n", code);
  }

  http.end();
}

// ── Setup ─────────────────────────────────────────────────────────────────────
void setup() {
  Serial.begin(115200);
  Serial.println("\nESPCam booting…");

  if (!initCamera()) {
    Serial.println("Halting – camera init failed");
    while (true) delay(1000);
  }

  connectWiFi();

  urlCheck  = "http://" + String(BACKEND_HOST) + "/espcam/check";
  urlUpload = "http://" + String(BACKEND_HOST) + "/espcam/upload";

  Serial.println("ESPCam ready. Polling " + urlCheck);
}

// ── Loop ──────────────────────────────────────────────────────────────────────
void loop() {
  if (checkForCapture()) {
    captureAndUpload();
  }
  delay(POLL_MS);
}
