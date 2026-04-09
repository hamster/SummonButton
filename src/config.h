#pragma once

// ─── Device identity ─────────────────────────────────────────────────────────
#define DEVICE_NAME         "Summon Button"
#define WIFI_AP_NAME        "SummonButton-Setup"  // hotspot name for WiFiManager

// ─── Pin assignments ─────────────────────────────────────────────────────────
// D1 Mini silkscreen labels → GPIO numbers
#define BUTTON_PIN          D5   // GPIO0 — INPUT_PULLUP, active LOW
#define LED_PIN             D2   // GPIO2 — WS2812B data
#define BATTERY_PIN         A0   // Analog — 0-3.2V via external voltage divider

// ─── Battery (optional) ───────────────────────────────────────────────────────
// Set to 1 if you have a voltage divider wired to A0, 0 to disable all battery
// monitoring (no ADC reads, no low-battery alerts, no % in notifications).
#define BATTERY_ENABLED     0

// ─── Battery ─────────────────────────────────────────────────────────────────
// External voltage divider: 100kΩ (high) + 220kΩ (low) from LiPo+ to GND.
// D1 Mini A0 input range: 0–3.2V (board has built-in 220k/100k divider).
// Combined divider ratio from battery to ESP ADC = 220/320 * (100/320) ≈ correct.
//
// Effective scaling back to battery voltage from raw ADC (0–1023):
//   Vbat = (raw / 1023.0) * 3.2 * (320.0 / 220.0)
// LiPo full = 4.2V, empty = 3.0V → mapped to 100% / 0%
#define BATTERY_DIVIDER_RATIO   (320.0f / 220.0f)  // external divider scale-back
#define BATTERY_ADC_VREF        3.2f               // D1 Mini A0 top of range
#define BATTERY_VOLT_FULL       4.2f
#define BATTERY_VOLT_EMPTY      3.0f
#define LOW_BATTERY_PCT         20

// ─── Dead-man watchdog (LWT equivalent via healthchecks.io) ──────────────────
// Ping URL is configured at runtime via the web UI (Config tab → Healthchecks).
// The device GETs this URL every WATCHDOG_INTERVAL_MS. If it goes silent
// (power loss, crash, prolonged WiFi outage), healthchecks.io fires Pushover.
#define WATCHDOG_INTERVAL_MS 300000UL  // ping every 5 minutes

// ─── Web portal ──────────────────────────────────────────────────────────────
// How long the built-in web UI stays active after boot (unless debug mode is
// enabled in the config tab).  After this window the WiFi modem is allowed to
// force-sleep between watchdog pings to save battery.
#define WEB_PORTAL_MS       60000UL    // 1 minute

// ─── Timing (all in milliseconds) ────────────────────────────────────────────
#define SUMMON_WINDOW_MS        30000UL    // how long to wait for ack before giving up
#define RESULT_DISPLAY_MS       15000UL    // how long to show green (ack) or red (timeout)
#define POLL_INTERVAL_MS         5000UL    // how often to poll Pushover receipt
#define BATTERY_CHECK_MS        300000UL   // check battery every 5 min
#define HEARTBEAT_INTERVAL_MS   21600000UL // alive ping every 6 hours
#define OFFLINE_ALERT_MS        300000UL   // alert if WiFi offline > 5 min
#define BOOT_FLASH_POST_MS       5000UL    // keep green 4Hz flash for 5 s after wifi connects at boot
#define LOW_BATT_PULSE_MS       10000UL    // red pulse period in IDLE when low battery

// ─── Pushover priority constants ─────────────────────────────────────────────
#define PO_PRIORITY_SILENT      -2
#define PO_PRIORITY_QUIET       -1
#define PO_PRIORITY_NORMAL       0
#define PO_PRIORITY_HIGH         1
#define PO_PRIORITY_EMERGENCY    2

// Emergency notification retry/expire (seconds, not ms — Pushover API)
#define PO_EMERGENCY_RETRY      30
#define PO_EMERGENCY_EXPIRE     300
