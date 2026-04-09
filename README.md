# Summon Button

A physical Wi-Fi button built on the **Wemos D1 Mini (ESP8266)** that sends an emergency [Pushover](https://pushover.net) notification when pressed. The recipient must acknowledge the alert in the Pushover app; the button's LED reflects the current state in real time.

A built-in web interface lets you monitor the device, view a live log, and update configuration without reflashing.

---

## Features

- **Release-to-summon** — notification fires when the button is released, not pressed, preventing accidental triggers during a reboot hold
- **LED feedback** — WS2812B NeoPixel shows every state transition: boot, connecting, waiting for ack, acknowledged, timed out, and more
- **30-second ack window** — polls the Pushover receipt endpoint every 5 s; green LED for 15 s on ack, red LED for 15 s on timeout
- **Dead-man watchdog** — pings [healthchecks.io](https://healthchecks.io) every 5 minutes; if the device goes silent you get alerted
- **6-hour heartbeat** — periodic "still alive" Pushover message with uptime
- **Web dashboard** — live status page auto-updates every 2 s; includes Pushover/watchdog health, ack state, and firmware version
- **Live log viewer** — last 30 log entries with timestamps, auto-refreshing in the browser
- **Web config** — update Pushover credentials, watchdog URL, WiFi network, and debug mode from the browser
- **Persistent config** — settings stored in LittleFS flash; survive OTA firmware updates
- **OTA updates** — flash new firmware from the browser without a USB connection
- **Battery-optimised** — modem sleep always on; web portal auto-disables after 1 minute so the WiFi modem can force-sleep between pings; debug mode keeps WiFi awake
- **Long-hold reboot** — hold 10 s → 4 Hz red flash for 5 s → sends "rebooting" Pushover → device restarts
- **Build versioning** — each build auto-increments a build number; compiled `.bin` is copied to `builds/`
- **Optional battery monitor** — voltage divider on A0, low-battery Pushover alert and LED pulse
- **Unconfigured mode** — boots and connects to WiFi without Pushover credentials; status page shows "Not configured" and all notification paths are safely skipped until credentials are saved

---

## Hardware

| Part | Notes |
|------|-------|
| Wemos D1 Mini (ESP8266) | Any equivalent ESP8266 board works |
| WS2812B NeoPixel (1 LED) | Data → D2 (GPIO4) |
| Momentary push button | One side → D5 (GPIO14), other → GND |
| Optional: LiPo + TP4056 | Voltage divider to A0 for battery % |

> **Note:** The button is wired only to D5 — do **not** connect it to the RST pin.

**Voltage divider (battery monitor, optional)**

```
LiPo+ ──┬── 100 kΩ ──┬── D1 Mini A0
         └── 220 kΩ ──┴── GND
```

---

## Pin assignments

| Signal | D1 Mini label | GPIO |
|--------|--------------|------|
| Button | D5 | 14 |
| LED data | D2 | 4 |
| Battery ADC | A0 | A0 |

---

## Quick start

### 1. Prerequisites

- [PlatformIO](https://platformio.org/) (VS Code extension or CLI)
- Pushover account — create a free application to get an **App Token** and note your **User Key**
- Optional: [healthchecks.io](https://healthchecks.io) account for the watchdog ping URL

### 2. Flash the firmware

```bash
pio run --target upload
```

Each build automatically increments the build number in `version.txt`, writes `src/version.h`, and copies the compiled `.bin` to `builds/firmware-buildN.bin`.

> **Important:** Use the web OTA interface for all subsequent updates. USB serial flash may erase the LittleFS config partition. After the first USB flash, use the OTA Update tab for everything.

### 3. Connect to WiFi

On first boot the device starts a captive-portal hotspot named **SummonButton-Setup**. The LED flashes red while the portal is open. Connect to it and enter your WiFi credentials. The portal stays open for 3 minutes; if nobody configures it the device restarts.

### 4. Configure credentials

Open the web interface within the first 60 seconds of boot (see step 5), go to the **Config tab**, and enter:

- Pushover App Token and User Key
- Healthchecks.io ping URL (optional)

Click **Save & Restart**. Settings are stored in the LittleFS filesystem partition and survive OTA firmware updates.

> The device boots and functions without Pushover credentials — the status page will show **Not configured** for Pushover and button presses will be silently ignored until credentials are saved.

### 5. Open the web interface

Find the device's IP address from the serial monitor or your router's DHCP list, then visit it in your browser within the **first 60 seconds**:

```
http://<device-ip>/
```

After 60 seconds the web portal shuts down to save power (unless **Debug mode** is enabled in the Config tab).

---

## Web interface

### Status tab

Polls `/api/status` every 2 seconds and displays:

| Field | Description |
|-------|-------------|
| WiFi | Connected / Disconnected |
| IP Address | Current LAN address |
| Signal (RSSI) | dBm, colour-coded green/amber/red |
| Pushover | Not configured / Not yet sent / OK / Last failed |
| Healthchecks | OK / Last failed / Not yet pinged |
| Ack | None / Waiting… / Acknowledged |
| Button | Released / PRESSED |
| LED | Current animation state |
| App State | Idle / Summoning / Timed Out / Acknowledged |
| Uptime | Hours, minutes, seconds since boot |
| Version | Firmware build number |

**Inactivity pause** — if no click, keypress, or touch is detected for 60 seconds, polling stops and a banner appears. Click **Resume** to restart.

### Config tab

| Field | Description |
|-------|-------------|
| Pushover App Token | Your Pushover application token |
| Pushover User Key | Your Pushover user key |
| Healthchecks Ping URL | `https://hc-ping.com/…` watchdog URL |
| WiFi SSID | Network to connect to after next restart |
| WiFi Password | Leave blank to keep the stored password |
| Debug mode | Keep web interface always on (uses more battery) |

Clicking **Save & Restart** writes settings to LittleFS and reboots in ~3 s.

#### Factory Reset

A **Danger Zone** section at the bottom of the Config tab contains a Factory Reset button. This:

1. Deletes the saved config from LittleFS
2. Erases the ESP8266 SDK's stored WiFi credentials
3. Reboots the device into first-time setup mode (AP captive portal)

All Pushover credentials, the watchdog URL, and WiFi settings must be re-entered after a factory reset.

### Log tab

Displays the last 30 log entries with uptime timestamps, auto-refreshing every 2 seconds. Useful for tracing the summon/ack flow and diagnosing issues without a serial connection. Entries scroll to the latest automatically.

### OTA Update tab

Upload a compiled `.bin` firmware file to flash over Wi-Fi. Config stored in LittleFS is preserved across OTA updates. Sleep timers are paused while this tab is open to prevent the device entering force sleep during the upload.

---

## Power management

The device has three power tiers:

| Mode | Current draw | When active |
|------|-------------|-------------|
| Normal (modem sleep) | ~15–20 mA | First 60 s after boot, during summon/ack, debug mode on |
| Force sleep (modem off) | ~5–8 mA | After 60 s with debug mode off, app idle |
| Watchdog wake | ~70 mA briefly | Once every 5 minutes to send the healthchecks ping |

**Force-sleep behaviour** — when the web portal expires and the device is idle, the WiFi modem is fully switched off. It wakes silently every 5 minutes to send the watchdog ping, then sleeps again. A button press also wakes the modem before sending the summon notification.

**To re-enable the web interface** after it has timed out, either power-cycle the device (the 60-second window restarts) or enable **Debug mode** before the portal closes.

---

## Button behaviour

| Action | LED | Notification |
|--------|-----|--------------|
| Press (hold) | Solid blue | — |
| Release → summon sent | Slow blue flash (500 ms) | Emergency Pushover sent |
| Ack received within 30 s | Solid green for 15 s | — |
| No ack within 30 s | Solid red for 15 s | — |
| Hold 10 s | 4 Hz red flash | — |
| Hold 15 s total | Reboot | "Summon Button rebooted" Pushover |

The long-hold reboot works in any app state. The summon fires on **release**, not press — pressing and holding to reboot will not accidentally send a summon notification.

---

## Boot sequence

| Stage | LED |
|-------|-----|
| Booting / connecting to WiFi | Green 4 Hz flash |
| WiFiManager portal open (AP mode) | Red flash |
| Connected — 5 s confirmation | Green 4 Hz flash continues |
| Ready | Off |

On successful connect the device sends a "Summon Button is now online." Pushover notification (if credentials are configured).

---

## REST API

| Method | Path | Description |
|--------|------|-------------|
| `GET` | `/` | Serves the web UI |
| `GET` | `/api/status` | JSON snapshot of device state |
| `GET` | `/api/log` | JSON array of last 30 log entries |
| `GET` | `/api/config` | JSON of current config (password omitted) |
| `POST` | `/api/config` | Update config and restart |
| `POST` | `/api/factory-reset` | Wipe config and reboot into setup mode |
| `POST` | `/update` | OTA firmware upload |

### `GET /api/status` response

```json
{
  "wifi": "Connected",
  "ip": "192.168.1.42",
  "rssi": -65,
  "appState": "Idle",
  "led": "Off",
  "button": false,
  "pushoverOk": true,
  "watchdogOk": true,
  "ack": "none",
  "version": "build 17",
  "uptimeSec": 3600
}
```

`pushoverOk` is `"unconfigured"` when no credentials are set, `null` until the first send attempt, then `true`/`false`. `ack` is `"none"`, `"pending"`, or `"ok"`.

### `GET /api/log` response

```json
{
  "entries": [
    "[6s] Booting build 17",
    "[6s] [Config] LittleFS mounted OK",
    "[6s] [Config] Loaded OK (debugMode=off, token=set)",
    "[9s] [WiFi] Connected, IP: 192.168.1.42",
    "[10s] [Pushover] Online notification sent OK"
  ]
}
```

### `POST /api/config` body

```json
{
  "poToken":   "app_token",
  "poUser":    "user_key",
  "hcUrl":     "https://hc-ping.com/uuid",
  "wifiSSID":  "MyNetwork",
  "wifiPass":  "hunter2",
  "debugMode": false
}
```

All fields are optional — only supplied fields are updated.

---

## LED states

| State | Colour / Pattern | When |
|-------|-----------------|------|
| Off | — | Idle |
| Boot Flash | Green 4 Hz flash | Booting, connecting to WiFi |
| AP Mode | Red flash | WiFiManager config portal open |
| Press Held | Solid blue | Button is held down |
| Summoning | Slow blue flash (500 ms) | Waiting for acknowledgment |
| Acknowledged | Solid green | Ack received — shows for 15 s |
| Timed Out | Solid red | No ack in 30 s — shows for 15 s |
| Low Battery | Brief red pulse | Battery ≤ 20 % (optional hardware) |
| Reboot Warning | 4 Hz red flash | Button held 10 s — reboot in 5 s |

---

## Configuration reference (`src/config.h`)

Credentials (Pushover tokens, watchdog URL, WiFi) are configured at runtime via the web UI and are not in `config.h`.

| Constant | Default | Description |
|----------|---------|-------------|
| `DEVICE_NAME` | `"Summon Button"` | Notification title |
| `WIFI_AP_NAME` | `"SummonButton-Setup"` | Captive-portal SSID |
| `WATCHDOG_INTERVAL_MS` | 300 000 | Watchdog ping period (ms) |
| `WEB_PORTAL_MS` | 60 000 | Web interface active window after boot (ms) |
| `SUMMON_WINDOW_MS` | 30 000 | How long to poll for ack before giving up (ms) |
| `RESULT_DISPLAY_MS` | 15 000 | How long to show green/red result LED (ms) |
| `POLL_INTERVAL_MS` | 5 000 | Receipt poll period (ms) |
| `HEARTBEAT_INTERVAL_MS` | 21 600 000 | Alive ping period (ms) |
| `BOOT_FLASH_POST_MS` | 5 000 | Extra green flash after WiFi connects at boot (ms) |
| `BATTERY_ENABLED` | `0` | Set to `1` to enable battery monitor |

---

## Project structure

```
src/
  config.h              Compile-time settings, pin assignments, timing
  version.h             Auto-generated build number (do not edit)
  main.cpp              Setup, loop, state machine, power management
  led_controller.h/cpp  NeoPixel animation states
  pushover_client.h/cpp Pushover HTTPS send + receipt polling
  web_server.h/cpp      Embedded web UI, REST API, log buffer, LittleFS config
  battery_monitor.h/cpp Optional LiPo % (enabled by BATTERY_ENABLED)
platformio.ini          PlatformIO board and library config
build_version.py        Pre/post build script: increments version, copies .bin
version.txt             Current build number (auto-managed)
builds/                 Compiled firmware binaries (firmware-buildN.bin)
```

---

## License

MIT
