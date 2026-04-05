# Solar Lock — Car Theft Detection System

Full-stack IoT security system: **FastAPI backend** + **ESP32 sensor** + **ESP32-CAM** + **Flutter mobile app**.

When motion is detected the camera captures a frame, YOLOv8 checks for a human, and the mobile app updates in real time.

---

## System Architecture

```
                        ┌──────────────────────────────┐
                        │   VPS  (Dokploy / Docker)    │
ESP32  ──"OK"/"m"────▶  │  POST  /esp32/status         │
ESP32  ◀─"HUMAN"─────   │  GET   /esp32/command        │
                        │                              │
ESPCam ──polls 2 s───▶  │  GET   /espcam/check         │
ESPCam ──JPEG POST───▶  │  POST  /espcam/upload        │
                        │        ↓ YOLOv8n             │
Flutter ──polls 3 s───▶ │  GET   /dashboard            │
                        └──────────────────────────────┘
```

| ESP32 signal | Camera result | App displays |
|---|---|---|
| `OK` | — | **STRONG** — System Armed (green) |
| `m` | No person | **MODERATE** — Suspicious Activity (yellow) |
| `m` | Person detected | **RISK** — System Alert (red) + alarm |

---

## Repository Structure

```
├── app/
│   ├── main.py          # All API endpoints
│   ├── models.py        # SQLAlchemy models (User, Vehicle, Alert)
│   ├── database.py      # SQLite engine
│   ├── auth.py          # JWT helpers
│   ├── deps.py          # FastAPI dependencies
│   └── vision.py        # YOLOv8n human detection
├── esp32/
│   └── esp32_main.ino   # ESP32 Arduino sketch
├── espcam/
│   └── espcam_server.ino # ESPCam Arduino sketch (polling client)
├── Dockerfile
├── requirements.txt
└── .env
```

---

## API Endpoints

| Method | Endpoint | Auth | Description |
|---|---|---|---|
| POST | `/auth/signup` | — | Register user |
| POST | `/auth/login` | — | Login, returns JWT |
| GET | `/dashboard` | JWT | Vehicle status + alert count (Flutter polls every 3 s) |
| GET | `/alerts` | JWT | List of alerts |
| DELETE | `/alerts/{id}` | JWT | Delete an alert |
| GET | `/vehicle/status` | JWT | Current stage only |
| POST | `/esp32/status` | secret | ESP32 reports `OK` or `m` |
| GET | `/esp32/command` | secret | ESP32 polls for `HUMAN`/`CLEAR` result |
| GET | `/espcam/check` | secret | ESPCam polls for capture trigger |
| POST | `/espcam/upload` | secret | ESPCam uploads JPEG, runs YOLOv8 |

---

## Local Development

**Requirements:** Python 3.11+

```bash
git clone https://github.com/Muhammadumer1997/Car-Theft-Full.git
cd Car-Theft-Full

pip install -r requirements.txt

# Create .env
cp .env.example .env   # then edit values

uvicorn app.main:app --host 0.0.0.0 --port 8000 --reload
```

Swagger docs available at `http://localhost:8000/docs`

### .env variables

```env
SECRET_KEY=your_long_random_secret
ALGORITHM=HS256
ACCESS_TOKEN_EXPIRE_MINUTES=10080
DEVICE_SECRET=solarlock123
```

---

## VPS Deployment (Dokploy)

1. **Install Dokploy** on your Hostinger VPS:
   ```bash
   curl -sSL https://dokploy.com/install.sh | sh
   ```
   Then open `http://YOUR_VPS_IP:3000` to set up Dokploy.

2. **Create app** in Dokploy → connect this GitHub repo → Build Type: **Dockerfile**

3. **Add environment variables** in Dokploy → Environment tab:
   - `SECRET_KEY`, `ALGORITHM`, `ACCESS_TOKEN_EXPIRE_MINUTES`, `DEVICE_SECRET`

4. **Add persistent volume** in Dokploy → Mounts tab:
   - Container path: `/app/data` (keeps the database alive across deploys)

5. **Set port** to `8000` → **Deploy**

6. **Add domain** in Dokploy → Domains tab (optionally enable SSL)

---

## ESP32 Setup

**Hardware:** ESP32 DevKit + vibration/PIR/reed sensor

**Libraries needed (Arduino Library Manager):**
- `ArduinoJson` by Benoit Blanchon

**Edit these values in [esp32/esp32_main.ino](esp32/esp32_main.ino):**

```cpp
const char* WIFI_SSID     = "YOUR_WIFI_SSID";
const char* WIFI_PASS     = "YOUR_WIFI_PASSWORD";
const char* BACKEND_HOST  = "yourdomain.com";  // VPS domain
const int   USER_ID       = 1;                 // from first login
const char* DEVICE_SECRET = "solarlock123";    // must match .env
const int   SENSOR_PIN    = 34;                // sensor data pin
const int   ALARM_PIN     = 2;                 // LED / buzzer pin
```

**Wiring:** Sensor OUT → GPIO 34, Sensor VCC → 3.3V, Sensor GND → GND

---

## ESPCam Setup

**Hardware:** AI-Thinker ESP32-CAM (OV2640)

**Arduino IDE settings:**
- Board: `AI Thinker ESP32-CAM`
- Partition: `Huge APP (3MB No OTA)`
- Board manager URL: `https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json`

**Edit these values in [espcam/espcam_server.ino](espcam/espcam_server.ino):**

```cpp
const char* WIFI_SSID     = "YOUR_WIFI_SSID";
const char* WIFI_PASS     = "YOUR_WIFI_PASSWORD";
const char* BACKEND_HOST  = "yourdomain.com";  // same as ESP32
const int   USER_ID       = 1;
const char* DEVICE_SECRET = "solarlock123";
```

The ESPCam **does not need a static IP** — it connects outbound to the VPS.

---

## Flutter Mobile App

Repository: [Car-Theft-Application](https://github.com/Muhammadumer1997/Car-Theft-Application)

Built with plain Flutter (not FlutterFlow).

### 1. Clone and install dependencies

```bash
git clone https://github.com/Muhammadumer1997/Car-Theft-Application.git
cd Car-Theft-Application
flutter pub get
```

### 2. Set the backend URL

Open `lib/core/api_endpoints.dart` and change the base URL to your VPS domain:

```dart
// Before
static const String baseUrl = "http://192.168.137.1:8000";

// After
static const String baseUrl = "https://yourdomain.com";
```

That is the **only file you need to change**.

### 3. Run the app

```bash
# Android (USB debugging on)
flutter run

# Release APK
flutter build apk --release
# Output: build/app/outputs/flutter-apk/app-release.apk
```

### How the app works with the backend

| App action | Endpoint called | What happens |
|---|---|---|
| Sign up | `POST /auth/signup` | Account created, JWT token saved |
| Log in | `POST /auth/login` | JWT token saved |
| Dashboard loads | `GET /dashboard` | Shows vehicle stage, battery, signal |
| Auto-refresh (3 s) | `GET /dashboard` | Stage updates live as ESP32 reports |
| Notifications tab | `GET /alerts` | Shows motion/human/clear history |
| Delete notification | `DELETE /alerts/{id}` | Removes alert |

### Security stage display

| Backend `stage` value | App label | Color |
|---|---|---|
| `strong` | STRONG — SYSTEM ARMED | Green |
| `moderate` | MODERATE — SUSPICIOUS ACTIVITY | Yellow |
| `risk` | RISK — SYSTEM ALERT | Red |

No code changes needed for stage display — the app already handles all three values.

---

## First-Time Setup Order

```
1. Deploy backend to VPS → note your domain
2. Register a user account via Flutter app (or POST /auth/signup)
3. Note the user_id returned (= 1 for first user)
4. Flash ESPCam  → set BACKEND_HOST + USER_ID + DEVICE_SECRET
5. Flash ESP32   → set BACKEND_HOST + USER_ID + DEVICE_SECRET
6. Open Flutter app → change baseUrl → run
```
"# Car-Theft-Full" 
