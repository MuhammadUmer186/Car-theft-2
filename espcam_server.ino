/*
 * Solar Lock – ESPCam HTTP Server
 * --------------------------------
 * Hardware: AI-Thinker ESP32-CAM (OV2640)
 *
 * What it does:
 *   - Connects to WiFi.
 *   - Runs a tiny HTTP server.
 *   - GET /capture  → takes one JPEG frame and returns it in the HTTP response.
 *   - The FastAPI backend calls this URL when ESP32 reports signal="m".
 *
 * ── THINGS TO CHANGE ─────────────────────────────────────────────────────────
 *  1. WIFI_SSID / WIFI_PASS → your WiFi network
 *  2. After flashing, open Serial Monitor (115200 baud) to read the IP address,
 *     then put that IP in backend .env as ESPCAM_IP=<that IP>.
 *
 * ── ARDUINO IDE SETUP ────────────────────────────────────────────────────────
 *  Board   : "AI Thinker ESP32-CAM"  (or ESP32 Wrover Module)
 *  Partition: "Huge APP (3MB No OTA)"
 *  Board Manager URL: https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json
 * ─────────────────────────────────────────────────────────────────────────────
 */

#include "esp_camera.h"
#include <WiFi.h>
#include "esp_http_server.h"

// ── USER CONFIG ───────────────────────────────────────────────────────────────
const char* WIFI_SSID = "YOUR_WIFI_SSID";
const char* WIFI_PASS = "YOUR_WIFI_PASSWORD";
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

httpd_handle_t camera_httpd = NULL;

// ── /capture handler ──────────────────────────────────────────────────────────
static esp_err_t capture_handler(httpd_req_t* req) {
  camera_fb_t* fb = esp_camera_fb_get();
  if (!fb) {
    Serial.println("Camera capture failed");
    httpd_resp_send_500(req);
    return ESP_FAIL;
  }

  httpd_resp_set_type(req, "image/jpeg");
  httpd_resp_set_hdr(req, "Content-Disposition", "inline; filename=capture.jpg");
  esp_err_t res = httpd_resp_send(req, (const char*)fb->buf, fb->len);
  esp_camera_fb_return(fb);

  Serial.println("Frame sent to backend");
  return res;
}

// ── Start HTTP server ─────────────────────────────────────────────────────────
void startCameraServer() {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.server_port = 80;

  httpd_uri_t capture_uri = {
    .uri     = "/capture",
    .method  = HTTP_GET,
    .handler = capture_handler,
    .user_ctx = NULL
  };

  if (httpd_start(&camera_httpd, &config) == ESP_OK) {
    httpd_register_uri_handler(camera_httpd, &capture_uri);
    Serial.println("HTTP server started on port 80");
  } else {
    Serial.println("Failed to start HTTP server");
  }
}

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
    config.frame_size   = FRAMESIZE_VGA;   // 640×480 – good balance for YOLO
    config.jpeg_quality = 10;              // lower = better quality
    config.fb_count     = 2;
  } else {
    config.frame_size   = FRAMESIZE_QVGA;  // 320×240 if no PSRAM
    config.jpeg_quality = 12;
    config.fb_count     = 1;
  }

  esp_err_t err = esp_camera_init(&config);
  if (err != ESP_OK) {
    Serial.printf("Camera init failed: 0x%x\n", err);
    return false;
  }

  // Improve image quality
  sensor_t* s = esp_camera_sensor_get();
  s->set_brightness(s, 0);   // -2 to 2
  s->set_contrast(s, 0);     // -2 to 2
  s->set_saturation(s, 0);   // -2 to 2
  s->set_sharpness(s, 0);    // -2 to 2
  s->set_whitebal(s, 1);     // auto white balance on

  return true;
}

void setup() {
  Serial.begin(115200);
  Serial.println("\nESPCam booting…");

  if (!initCamera()) {
    Serial.println("Camera init failed – halting");
    while (true) delay(1000);
  }

  Serial.print("Connecting to WiFi");
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();
  Serial.println("WiFi connected!");
  Serial.print("ESPCam IP address: ");
  Serial.println(WiFi.localIP());
  Serial.println("→ Put this IP in backend .env as  ESPCAM_IP=<above IP>");

  startCameraServer();
  Serial.println("Ready. Waiting for /capture requests…");
}

void loop() {
  // HTTP server runs in background via ESP-IDF tasks.
  // Nothing needed here.
  delay(10000);
}
