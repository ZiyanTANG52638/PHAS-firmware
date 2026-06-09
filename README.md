# PHAS — Personalised Heat Alert System

> ESP32-C3 · SHT31 · MPU6050 · AP-First · Live Server

PHAS is a wearable heat-risk monitoring system for elderly pedestrians. It reads ambient temperature, humidity, and body movement in real time, evaluates a 4-level PHAS risk score, and surfaces actionable guidance to a mobile-optimised web app.

---

## Project Architecture

```
PHAS-firmware/
│
├── firmware/                   ← PlatformIO project (open THIS folder in VS Code)
│   ├── platformio.ini
│   └── src/
│       └── main.cpp            ← ESP32 firmware: sensors + JSON API only
│
├── web/                        ← Frontend (open in Live Server for development)
│   ├── index.html              ← User app (PHAS status + route + community)
│   ├── style.css               ← User app styles
│   ├── app.js                  ← User app logic + API_BASE config
│   ├── dashboard.html          ← Engineering dashboard
│   ├── dashboard.css           ← Dashboard styles
│   └── dashboard.js            ← Dashboard logic + charts
│
└── README.md
```

### Design Principles

| Concern | Where it lives |
|---|---|
| Sensor reading & PHAS logic | `firmware/src/main.cpp` |
| JSON telemetry API (`/data`) | `firmware/src/main.cpp` |
| UI layout & structure | `web/index.html`, `web/dashboard.html` |
| Visual design | `web/style.css`, `web/dashboard.css` |
| Behaviour & data fetching | `web/app.js`, `web/dashboard.js` |

**The firmware never rebuilds when you edit the UI.** Only `web/` files change.

---

## Hardware

| Component | Role | I2C Address |
|---|---|---|
| ESP32-C3 DevKitM-1 | MCU + Wi-Fi + Web server | — |
| Adafruit SHT31 | Temperature + Humidity | `0x44` |
| Adafruit MPU6050 | Accelerometer + Gyroscope | `0x68` |

**I2C Pins (ESP32-C3):**
- SDA → GPIO 8
- SCL → GPIO 9

---

## PHAS Risk Levels

| Level | Label | Trigger Conditions |
|---|---|---|
| 1 | SAFE | All readings normal |
| 2 | CAUTION | Temp ≥ 28°C or Humidity ≥ 70% or movement spike |
| 3 | WARNING | Temp ≥ 31°C + Humidity ≥ 70%, or sustained movement anomaly |
| 4 | DANGER | Temp ≥ 34°C, or compound multi-sensor threshold breach |

Levels use a **debounce counter** (2–4 consecutive readings) to prevent false triggers from transient sensor noise.

---

## Network Strategy — AP-First

PHAS uses **AP-First mode** for reliable outdoor demos. The ESP32 creates its own Wi-Fi hotspot at boot — no router or internet connection required.

| Setting | Value |
|---|---|
| Wi-Fi SSID | `PHAS-Device` |
| Password | `phas123456` |
| Device IP | `192.168.4.1` (fixed) |
| API endpoint | `http://192.168.4.1/data` |
| Health check | `http://192.168.4.1/health` |

**Why AP-First?**
- Works outdoors with no router
- Fixed IP — no DNS, no mDNS, no discovery needed
- Browser connects directly to the device
- CORS enabled — frontend works from Live Server or any origin

---

## Development Workflow

### A. Upload Firmware → Connect → Open App

**Step 1 — Upload firmware to ESP32**

```
File → Open Folder → PHAS-firmware/firmware/
```

Then upload via PlatformIO (see [Section B](#b-esp32-firmware-upload) below).

**Step 2 — Connect to PHAS-Device hotspot**

On your phone, tablet, or laptop:
- Wi-Fi: **PHAS-Device**
- Password: **phas123456**

**Step 3 — Open the app**

In your browser:
```
http://192.168.4.1
```

The PHAS user app loads and fetches live sensor data immediately.

**Step 4 (optional) — Engineering Dashboard**

```
http://192.168.4.1/health    → JSON device status
```

Or open `web/dashboard.html` in a browser (requires Live Server or local file serving).

---

### B. ESP32 Firmware Upload

The firmware project lives in `firmware/`. Open **that subfolder** as your PlatformIO workspace.

**Step 1 — Open firmware folder**

```
File → Open Folder → PHAS-firmware/firmware/
```

PlatformIO detects `firmware/platformio.ini` automatically.

**Step 2 — Install dependencies**

PlatformIO fetches libraries automatically on first build:
- `Adafruit SHT31 Library`
- `Adafruit BusIO`
- `Adafruit MPU6050`
- `Adafruit Unified Sensor`
- `ESPmDNS` (bundled with ESP32 Arduino core — no entry needed)

**Step 3 — Build and upload**

```bash
# From inside the firmware/ directory:
pio run --target upload

# Or use the PlatformIO toolbar in VS Code (→ Upload button)
```

**Step 4 — Monitor serial output**

```bash
pio device monitor
```

Expected output after boot:
```
PHAS firmware start (refactored — UI served separately)
I2C scan start
Found device at 0x44
Found device at 0x68
I2C scan done
SHT31 OK
MPU6050 OK
┌─────────────────────────────────────────┐
│          PHAS AP Mode Started           │
├─────────────────────────────────────────┤
│ SSID     : PHAS-Device                  │
│ Password : phas123456                   │
│ AP IP    : 192.168.4.1                  │
│ Browser  : http://192.168.4.1           │
├─────────────────────────────────────────┤
│ 1. Connect device to WiFi: PHAS-Device  │
│ 2. Open: http://192.168.4.1             │
└─────────────────────────────────────────┘
Web server ready. Available endpoints:
  GET  /         → Device info page
  GET  /health   → JSON health check
  GET  /data     → JSON sensor telemetry
```

---

### C. Accessing the Device

#### Default — AP Mode (always active)

ESP32 always starts as a hotspot. No configuration needed.

| Step | Action |
|---|---|
| 1 | Connect to Wi-Fi: **PHAS-Device** / `phas123456` |
| 2 | Open browser: **http://192.168.4.1** |
| 3 | App loads and shows live sensor data |

#### Optional — STA Mode (router connection)

To connect to a home router instead, edit `firmware/src/main.cpp`:

```cpp
// Uncomment and fill in:
// WiFi.mode(WIFI_STA);
// WiFi.begin(WIFI_SSID, WIFI_PASS);
```

Set credentials at the top of the file:
```cpp
const char* WIFI_SSID = "your_router_ssid";
const char* WIFI_PASS = "your_router_password";
```

Then update `API_BASE` in `web/app.js` and `web/dashboard.js` to the router-assigned IP.

---

### D. Frontend Development with Live Server

To edit the UI without rebuilding firmware:

**Step 1 — Install Live Server** (VSCode extension `ritwickdey.LiveServer`)

**Step 2 — Connect your laptop to PHAS-Device Wi-Fi**

**Step 3 — Right-click `web/index.html` → Open with Live Server**

Browser opens at `http://127.0.0.1:5500/web/index.html`.  
The page fetches data from `http://192.168.4.1/data` via the `API_BASE` constant.

> **CORS is enabled** — cross-origin fetch from `localhost:5500` works out of the box.

**Step 4 — Edit and save any `web/` file**

Browser reloads instantly. **No firmware rebuild. No USB cable. No upload.**

---

## API Reference

Base URL (AP mode, always): `http://192.168.4.1`

### `GET /data`

Returns a JSON object with all current sensor readings and PHAS evaluation. Polled every 1 second by the frontend.

**Response:**

```json
{
  "temp":          26.45,
  "humidity":      61.20,
  "accelMag":      9.82,
  "gyroMag":       0.03,
  "ax":  0.12, "ay": -0.05, "az": 9.81,
  "gx":  0.01, "gy":  0.02, "gz": 0.00,
  "level":         1,
  "levelText":     "SAFE",
  "advice":        "Route looks good. Continue your walk as planned.",
  "status":        "Sensors OK",
  "ip":            "192.168.4.1",
  "color":         "#16a34a",
  "lastUpdateSec": 12,
  "tempHistory":   [25.1, 25.3, 25.8, "..."],
  "humHistory":    [60.2, 61.0, 61.5, "..."],
  "levelHistory":  [1, 1, 2, "..."]
}
```

### `GET /health`

Lightweight health check. Use this to verify the device is online before loading the full app.

**Response:**

```json
{
  "ok":   true,
  "mode": "ap",
  "ip":   "192.168.4.1",
  "url":  "http://192.168.4.1"
}
```

### `GET /`

Returns a minimal HTML status page with connection instructions.

### `OPTIONS /data`, `OPTIONS /health`

CORS preflight handlers. Return `200 OK` with `Access-Control-Allow-Origin: *` headers.

---

## Configuring `API_BASE`

Both `web/app.js` and `web/dashboard.js` have a single line at the top:

```js
// 🔧 AP-First (default — always works):
const API_BASE = "http://192.168.4.1";

// Optional: STA mode (if you've enabled router connection in firmware):
// const API_BASE = "http://192.168.1.42";   // router-assigned IP
```

Change one line. Save. Browser reloads instantly via Live Server. **No firmware rebuild needed.**

---

## Future Deployment

### GitHub Pages (static hosting)

The `web/` folder is a self-contained static site. Deploy it directly:

**Option A — GitHub Pages (manual)**

1. Push the repo to GitHub.
2. Go to **Settings → Pages**.
3. Set source to `main` branch, `/web` folder (or `/docs` if renamed).
4. Your app is live at `https://yourusername.github.io/PHAS-firmware/`.

**Option B — GitHub Actions (auto-deploy on push)**

Create `.github/workflows/deploy.yml`:

```yaml
name: Deploy Web to GitHub Pages
on:
  push:
    branches: [main]
    paths:
      - 'web/**'

jobs:
  deploy:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v4
      - uses: peaceiris/actions-gh-pages@v4
        with:
          github_token: ${{ secrets.GITHUB_TOKEN }}
          publish_dir: ./web
```

> **Important:** When deployed to GitHub Pages, `API_BASE` must still point at your ESP32 device IP or `phas.local`. The frontend is just HTML/CSS/JS — it always fetches data from the physical device.

---

## File Responsibilities at a Glance

| File | Responsibility |
|---|---|
| `firmware/src/main.cpp` | Sensor polling, PHAS evaluation, JSON API, mDNS, CORS |
| `firmware/platformio.ini` | Board config, library dependencies |
| `web/index.html` | App HTML structure — monitor, route, community sections |
| `web/style.css` | All visual design: layout, cards, colours, animations |
| `web/app.js` | `API_BASE`, data fetching, PHAS level → DOM updates, toasts |
| `web/dashboard.html` | Engineering dashboard HTML |
| `web/dashboard.css` | Dashboard layout and chart container styles |
| `web/dashboard.js` | `API_BASE`, data fetching, Canvas chart rendering |

---

## Troubleshooting

| Symptom | Likely Cause | Fix |
|---|---|---|
| `⚠️ Device connection lost` in app | Not connected to PHAS-Device Wi-Fi | Connect laptop/phone to **PHAS-Device** (`phas123456`), then reload |
| `⚠️ Device connection lost` in app | Wrong `API_BASE` | Confirm `API_BASE = "http://192.168.4.1"` in `app.js` and `dashboard.js` |
| Browser can't reach `192.168.4.1` | Wi-Fi not connected to PHAS-Device | Check Wi-Fi settings; ESP32 must be powered on |
| Sensors show `-` | SHT31 or MPU6050 not found on I2C | Check wiring to GPIO 8/9; run `pio device monitor` |
| CORS error in browser console | Stale firmware without CORS headers | Re-upload latest `firmware/src/main.cpp` |
| `/health` returns nothing | Wrong IP or device not running | Verify device is on and try `http://192.168.4.1/health` directly |
| Want to use router Wi-Fi | STA mode needed | Uncomment STA block in `startWiFi()`, set credentials, re-upload |
