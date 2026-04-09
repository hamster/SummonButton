#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <WiFiClientSecure.h>
#include <WiFiManager.h>

#include "config.h"
#include "version.h"
#include "led_controller.h"
#include "pushover_client.h"
#include "web_server.h"
#if BATTERY_ENABLED
#include "battery_monitor.h"
#endif

// ─── Global objects ───────────────────────────────────────────────────────────
LedController    led;
PushoverClient   pushover;
SummonWebServer  webServer;
#if BATTERY_ENABLED
BatteryMonitor   battery;
#endif

// ─── State machine ────────────────────────────────────────────────────────────
enum class AppState { IDLE, SUMMONING, TIMED_OUT, ACKNOWLEDGED };
static AppState appState = AppState::IDLE;

// ─── Timing bookkeeping ───────────────────────────────────────────────────────
static unsigned long summonStartedAt    = 0;
static unsigned long acknowledgedAt     = 0;
static unsigned long resultAt           = 0;  // when TIMED_OUT or ACKNOWLEDGED began
static unsigned long lastPollAt         = 0;
static unsigned long lastHeartbeatAt    = 0;
static unsigned long lastWatchdogPingAt = 0;
static unsigned long wifiLostAt         = 0;
static unsigned long webPortalOpenedAt  = 0;   // millis() when boot completed
static unsigned long restartAt          = 0;   // non-zero = pending restart
static bool          wifiWasLost        = false;
#if BATTERY_ENABLED
static unsigned long lastBatteryCheckAt = 0;
static unsigned long lastLowBattPulseAt = 0;
static bool          lowBattAlertSent   = false;
#endif

// ─── Receipt token for current emergency notification ─────────────────────────
static String currentReceipt;

// ─── Button state ─────────────────────────────────────────────────────────────
static bool          lastButtonRaw  = HIGH;
static bool          buttonPressed  = false;  // single-shot flag, debounced press
static unsigned long lastDebounceAt = 0;
static bool          debouncedState = HIGH;

// ─── Button hold / reboot-warning state ──────────────────────────────────────
static unsigned long holdSince        = 0;     // millis() when debounced LOW began
static bool          inWarnPhase     = false;
static unsigned long warnSince       = 0;     // millis() when REBOOT_WARN LED started
static bool          rebootMsgSent   = false; // true once the "rebooting" pushover fires

// ─── Power management ─────────────────────────────────────────────────────────
static bool wifiSleeping = false;        // true while WiFi modem is force-slept

// ─── Forward declarations ─────────────────────────────────────────────────────
void readButton();
void checkButtonHold();
void handleSummon();
void handlePolling();
void handleAckTimeout();
void checkHeartbeat();
void pingWatchdog();
void checkConnectivity();
void updateWebStatus();
bool exitForceSleep();        // returns true if WiFi is connected after wake
void enterForceSleep();
bool hasPushoverCredentials();
String buildSummonMessage();
#if BATTERY_ENABLED
void checkBattery();
#endif

// ─────────────────────────────────────────────────────────────────────────────
void setup() {
    Serial.begin(115200);
    Serial.println("\n[SummonButton] Booting... " BUILD_VERSION);
    appLog("Booting " BUILD_VERSION);

    pinMode(BUTTON_PIN, INPUT_PULLUP);
    led.begin();
    led.setState(LedState::BOOT_FLASH);  // green 4 Hz while connecting

    // Load runtime config (falls back to compile-time defaults on first boot)
    webServer.loadConfig();
    pushover.setCredentials(webServer.config.pushoverAppToken,
                            webServer.config.pushoverUserKey);

    // ── WiFi connection ───────────────────────────────────────────────────────
    // Try config-tab credentials first, then fall back to WiFiManager portal.
    if (webServer.config.wifiSSID[0] != '\0') {
        Serial.print("[WiFi] Trying saved SSID: ");
        Serial.println(webServer.config.wifiSSID);
        WiFi.mode(WIFI_STA);
        WiFi.begin(webServer.config.wifiSSID, webServer.config.wifiPassword);
        unsigned long t0 = millis();
        while (WiFi.status() != WL_CONNECTED && millis() - t0 < 15000UL) {
            led.update();
            delay(200);
        }
    }

    if (WiFi.status() != WL_CONNECTED) {
        // Could not connect — open WiFiManager config portal
        WiFiManager wm;
        wm.setConfigPortalTimeout(180);
        // Show AP mode LED when the portal opens (WiFiManager blocks, so we
        // can't animate, but we set the state so the LED reflects the mode)
        wm.setAPCallback([](WiFiManager*) {
            Serial.println("[WiFi] AP mode — waiting for config");
        });
        led.setState(LedState::AP_MODE);
        bool connected = wm.autoConnect(WIFI_AP_NAME);
        if (!connected) {
            Serial.println("[WiFi] Config portal timed out, restarting...");
            ESP.restart();
        }
        // Reconnected via portal — switch back to boot flash
        led.setState(LedState::BOOT_FLASH);
    }

    Serial.print("[WiFi] Connected, IP: ");
    Serial.println(WiFi.localIP());
    appLog(String("[WiFi] Connected, IP: ") + WiFi.localIP().toString());

    // Enable modem sleep — the WiFi radio sleeps between DTIM beacon intervals
    // automatically, saving ~40–50 mA during idle periods.
    WiFi.setSleepMode(WIFI_MODEM_SLEEP);

    // Flash green for 5 more seconds after connect
    {
        unsigned long flashEnd = millis() + BOOT_FLASH_POST_MS;
        while (millis() < flashEnd) {
            led.update();
            delay(50);
        }
    }

    led.setState(LedState::OFF);
    webServer.begin();

    // Announce online
    webServer.status.pushoverConfigured =
        (webServer.config.pushoverAppToken[0] != '\0' &&
         webServer.config.pushoverUserKey[0]  != '\0');
    if (webServer.status.pushoverConfigured) {
        SendResult r = pushover.send(DEVICE_NAME, "Summon Button is now online.",
                                     PO_PRIORITY_QUIET);
        webServer.status.pushoverLastOk   = r.ok;
        webServer.status.pushoverEverSent = true;
        appLog(r.ok ? "[Pushover] Online notification sent OK"
                    : (String("[Pushover] Online notification FAILED: ") + r.errorMsg).c_str());
    } else {
        appLog("[Pushover] No credentials configured — skipping notifications");
    }

    // Ping watchdog immediately on boot
    pingWatchdog();

    webPortalOpenedAt  = millis();
    lastHeartbeatAt    = millis();
    lastWatchdogPingAt = millis();
#if BATTERY_ENABLED
    lastBatteryCheckAt = millis();
#endif
}

// ─────────────────────────────────────────────────────────────────────────────
void loop() {
    led.update();
    readButton();
    checkButtonHold();

    // ── Reboot-warning phase (10 s hold detected) ─────────────────────────────
    // Flash red for 5 s, send a pushover just before reboot, then restart.
    if (inWarnPhase) {
        unsigned long warnElapsed = millis() - warnSince;
        // Send the pushover once after 4 s (1 s before reboot) so WiFi has time
        if (!rebootMsgSent && warnElapsed >= 4000UL) {
            rebootMsgSent = true;
            if (!wifiSleeping && WiFi.status() == WL_CONNECTED &&
                hasPushoverCredentials()) {
                pushover.send(DEVICE_NAME, "Summon Button rebooted.",
                              PO_PRIORITY_QUIET);
            }
        }
        if (warnElapsed >= 5000UL) {
            appLog("[Hold] Rebooting");
            ESP.restart();
        }
        return;
    }

    // ── Deferred restart after a config save ──────────────────────────────────
    if (webServer.restartRequested && restartAt == 0) {
        restartAt = millis() + 3000UL;
    }
    if (restartAt > 0 && millis() >= restartAt) {
        appLog("[Web] Restarting for new config");
        ESP.restart();
    }

    // ── Deferred factory reset ────────────────────────────────────────────────
    if (webServer.factoryResetRequested && restartAt == 0) {
        restartAt = millis() + 3000UL;  // reuse restartAt for the delay
    }
    if (webServer.factoryResetRequested && restartAt > 0 && millis() >= restartAt) {
        appLog("[System] Factory reset — clearing WiFi credentials and restarting");
        WiFi.disconnect(true);  // erases SDK-stored WiFi credentials
        delay(100);
        ESP.restart();
    }

    // ── Low-power mode ────────────────────────────────────────────────────────
    // When the web portal has timed out (and debug mode is off) and the app is
    // idle, force-sleep the WiFi modem between watchdog pings.  This drops
    // current from ~20 mA (modem sleep) to ~5-8 mA (modem off).
    //
    // The OTA tab extends otaKeepAwakeUntil every 15 s while it is open, which
    // prevents the portal from expiring and prevents force-sleep so that the
    // upload can proceed without interruption.
    bool otaActive     = (webServer.otaKeepAwakeUntil > 0 &&
                          millis() <= webServer.otaKeepAwakeUntil);
    bool portalExpired = !webServer.config.debugMode && !otaActive &&
                         (millis() - webPortalOpenedAt >= WEB_PORTAL_MS);

    if (portalExpired && appState == AppState::IDLE) {
        if (!wifiSleeping) {
            Serial.println("[Power] Portal expired, entering force sleep");
            enterForceSleep();
        }

        // Button debounce still runs (above); check for a press here.
        if (buttonPressed) {
            buttonPressed = false;
            exitForceSleep();
            if (WiFi.status() == WL_CONNECTED) {
                handleSummon();
            }
            return;
        }

        // Wake for the periodic watchdog ping, then sleep again.
        if (millis() - lastWatchdogPingAt >= WATCHDOG_INTERVAL_MS) {
            if (exitForceSleep()) {
                pingWatchdog();
            }
            enterForceSleep();
        }

        delay(10);  // yield; modem off — very low current
        return;
    }

    // ── Normal (awake) mode ───────────────────────────────────────────────────
    if (wifiSleeping) {
        // Waking from force sleep because we left IDLE or debug mode was enabled
        exitForceSleep();
    }

    updateWebStatus();
    webServer.handle();
    checkConnectivity();

    if (WiFi.status() != WL_CONNECTED) {
        return;
    }

    switch (appState) {
        case AppState::IDLE:
            if (buttonPressed) {
                buttonPressed = false;
                handleSummon();
            }
#if BATTERY_ENABLED
            if (millis() - lastLowBattPulseAt >= LOW_BATT_PULSE_MS) {
                int pct = battery.readPercent();
                if (pct >= 0 && pct <= LOW_BATTERY_PCT) {
                    lastLowBattPulseAt = millis();
                    led.setState(LedState::LOW_BATTERY);
                }
            }
            checkBattery();
#endif
            checkHeartbeat();
            pingWatchdog();
            break;

        case AppState::SUMMONING:
            buttonPressed = false;
            handlePolling();
            handleAckTimeout();
            pingWatchdog();
            break;

        case AppState::TIMED_OUT:
            // Solid red for RESULT_DISPLAY_MS, then back to idle
            if (millis() - resultAt >= RESULT_DISPLAY_MS) {
                appLog("[State] TIMED_OUT -> IDLE");
                appState = AppState::IDLE;
                led.setState(LedState::OFF);
            }
            pingWatchdog();
            break;

        case AppState::ACKNOWLEDGED:
            // Solid green for RESULT_DISPLAY_MS, then back to idle
            if (millis() - resultAt >= RESULT_DISPLAY_MS) {
                appLog("[State] ACKNOWLEDGED -> IDLE");
                appState = AppState::IDLE;
                led.setState(LedState::OFF);
            }
            pingWatchdog();
            break;
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Power helpers
// ─────────────────────────────────────────────────────────────────────────────

void enterForceSleep() {
    if (wifiSleeping) return;
    WiFi.forceSleepBegin();
    wifiSleeping = true;
}

// Returns true if WiFi is connected after waking.
bool exitForceSleep() {
    if (!wifiSleeping) return (WiFi.status() == WL_CONNECTED);

    WiFi.forceSleepWake();
    wifiSleeping = false;
    delay(1);  // SDK needs a moment after wake

    if (webServer.config.wifiSSID[0] != '\0') {
        WiFi.begin(webServer.config.wifiSSID, webServer.config.wifiPassword);
    } else {
        WiFi.begin();  // reconnect using last known credentials
    }

    // Reconnect silently — no LED change during background wake/reconnect
    unsigned long t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < 20000UL) {
        delay(100);
    }

    bool ok = (WiFi.status() == WL_CONNECTED);
    if (ok) {
        Serial.println("[Power] Woke from force sleep, WiFi connected");
    } else {
        Serial.println("[Power] Woke from force sleep, WiFi failed");
    }
    return ok;
}

// ─────────────────────────────────────────────────────────────────────────────
// Button read + debounce
// ─────────────────────────────────────────────────────────────────────────────

void readButton() {
    bool raw = digitalRead(BUTTON_PIN);

    if (raw != lastButtonRaw) {
        lastDebounceAt = millis();
    }
    lastButtonRaw = raw;

    if (millis() - lastDebounceAt >= 50UL) {
        if (raw == LOW && debouncedState == HIGH) {
            // Falling edge — button pressed
            debouncedState = LOW;
            holdSince = millis();   // start tracking hold duration
            if (appState == AppState::IDLE) {
                led.setState(LedState::PRESS_HELD);  // green while held
            }
        } else if (raw == HIGH && debouncedState == LOW) {
            // Rising edge — button released
            debouncedState = HIGH;
            if (!inWarnPhase && holdSince > 0 && appState == AppState::IDLE) {
                buttonPressed = true;   // fire summon on release
            }
            holdSince = 0;              // cancel hold tracking
        }
    }
}

// ─────────────────────────────────────────────────────────────────────────────
// Long-hold detection: 10 s → REBOOT_WARN (4 Hz red flash) → 5 s → restart
// Works in any app state.
// ─────────────────────────────────────────────────────────────────────────────

void checkButtonHold() {
    if (inWarnPhase) return;  // already committed to reboot

    if (debouncedState == LOW && holdSince > 0) {
        if (millis() - holdSince >= 10000UL) {
            inWarnPhase   = true;
            warnSince     = millis();
            buttonPressed = false;   // discard any pending summon
            if (wifiSleeping) {
                // Wake briefly so LED can show the warning
                WiFi.forceSleepWake();
                wifiSleeping = false;
                delay(1);
            }
            led.setState(LedState::REBOOT_WARN);
            appLog("[Hold] 10s hold - reboot warning");
        }
    }
}

// ─────────────────────────────────────────────────────────────────────────────

void handleSummon() {
    appLog("[State] IDLE -> SUMMONING");

    if (!hasPushoverCredentials()) {
        appLog("[Pushover] No credentials — summon blocked");
        return;
    }

    appState = AppState::SUMMONING;
    summonStartedAt = millis();
    lastPollAt = 0;
    led.setState(LedState::SUMMONING);

    String msg = buildSummonMessage();
    SendResult result = pushover.send(
        DEVICE_NAME, msg,
        PO_PRIORITY_EMERGENCY,
        PO_EMERGENCY_RETRY,
        PO_EMERGENCY_EXPIRE
    );

    webServer.status.pushoverLastOk   = result.ok;
    webServer.status.pushoverEverSent = true;
    webServer.status.ackPending       = result.ok;
    webServer.status.ackReceived      = false;

    if (result.ok) {
        currentReceipt = result.receipt;
        appLog(String("[Pushover] Sent OK, receipt: ") + currentReceipt);
    } else {
        appLog(String("[Pushover] Send FAILED: ") + result.errorMsg);
        appState = AppState::IDLE;
        led.setState(LedState::OFF);
    }
}

// ─────────────────────────────────────────────────────────────────────────────

void handlePolling() {
    if (millis() - lastPollAt < POLL_INTERVAL_MS) return;
    lastPollAt = millis();

    if (currentReceipt.isEmpty()) return;

    PollResult result = pushover.pollReceipt(currentReceipt);
    if (!result.ok) {
        appLog(String("[Pushover] Poll error: ") + result.errorMsg);
        return;
    }

    if (result.acknowledged) {
        appLog("[State] SUMMONING -> ACKNOWLEDGED");
        appState        = AppState::ACKNOWLEDGED;
        resultAt        = millis();
        acknowledgedAt  = millis();
        led.setState(LedState::ACKNOWLEDGED);
        currentReceipt = "";
        webServer.status.ackReceived = true;
        webServer.status.ackPending  = false;
    }
}

// ─────────────────────────────────────────────────────────────────────────────

void handleAckTimeout() {
    if (millis() - summonStartedAt < SUMMON_WINDOW_MS) return;

    appLog("[State] SUMMONING -> TIMED_OUT (no ack in 30s)");
    appState       = AppState::TIMED_OUT;
    resultAt       = millis();
    currentReceipt = "";
    webServer.status.ackPending = false;
    led.setState(LedState::ACK_TIMEOUT);  // solid red
}

// ─────────────────────────────────────────────────────────────────────────────

void pingWatchdog() {
    if (millis() - lastWatchdogPingAt < WATCHDOG_INTERVAL_MS) return;
    lastWatchdogPingAt = millis();

    const char* url = webServer.config.watchdogUrl;
    if (!url || url[0] == '\0') return;

    bool isHttps = (strncmp(url, "https://", 8) == 0);
    const char* afterScheme = url + (isHttps ? 8 : 7);
    const char* slash = strchr(afterScheme, '/');

    char host[64];
    char path[96];

    if (slash) {
        size_t hostLen = (size_t)(slash - afterScheme);
        if (hostLen >= sizeof(host)) hostLen = sizeof(host) - 1;
        memcpy(host, afterScheme, hostLen);
        host[hostLen] = '\0';
        strlcpy(path, slash, sizeof(path));
    } else {
        strlcpy(host, afterScheme, sizeof(host));
        strlcpy(path, "/",        sizeof(path));
    }

    bool ok = false;

    auto doGet = [&](Client& client) {
        if (!client.connect(host, isHttps ? 443 : 80)) return;
        client.print(F("GET "));
        client.print(path);
        client.print(F(" HTTP/1.1\r\nHost: "));
        client.print(host);
        client.print(F("\r\nConnection: close\r\n\r\n"));
        unsigned long deadline = millis() + 3000UL;
        while (!client.available() && millis() < deadline) delay(10);
        client.stop();
        ok = true;
    };

    if (isHttps) {
        WiFiClientSecure c;
        c.setInsecure();
        doGet(c);
    } else {
        WiFiClient c;
        doGet(c);
    }

    webServer.status.watchdogLastOk     = ok;
    webServer.status.watchdogEverPinged = true;
    Serial.println(ok ? "[Watchdog] Ping sent" : "[Watchdog] Ping failed");
}

// ─────────────────────────────────────────────────────────────────────────────

void checkHeartbeat() {
    if (millis() - lastHeartbeatAt < HEARTBEAT_INTERVAL_MS) return;
    lastHeartbeatAt = millis();
    if (!hasPushoverCredentials()) return;

    unsigned long uptimeSec = millis() / 1000UL;
    unsigned long hours     = uptimeSec / 3600;
    unsigned long minutes   = (uptimeSec % 3600) / 60;

    String msg = "Still online. Uptime: " + String(hours) + "h " + String(minutes) + "m";
#if BATTERY_ENABLED
    int pct = battery.readPercent();
    if (pct >= 0) {
        msg += ", Battery: " + String(pct) + "%";
    }
#endif
    SendResult r = pushover.send(DEVICE_NAME, msg, PO_PRIORITY_SILENT);
    webServer.status.pushoverLastOk   = r.ok;
    webServer.status.pushoverEverSent = true;
}

// ─────────────────────────────────────────────────────────────────────────────

void checkConnectivity() {
    bool connected = (WiFi.status() == WL_CONNECTED);

    if (!connected) {
        if (!wifiWasLost) {
            wifiWasLost = true;
            wifiLostAt  = millis();
            Serial.println("[WiFi] Connection lost.");
            // No LED change — reconnect silently to avoid spurious flashes
        }
        WiFi.reconnect();
        return;
    }

    if (wifiWasLost) {
        unsigned long offlineMs = millis() - wifiLostAt;
        wifiWasLost = false;
        Serial.println("[WiFi] Reconnected.");

        if (offlineMs >= OFFLINE_ALERT_MS && hasPushoverCredentials()) {
            unsigned long offlineMin = offlineMs / 60000UL;
            String msg = "Reconnected after being offline for " + String(offlineMin) + " minute(s).";
            SendResult r = pushover.send(DEVICE_NAME, msg, PO_PRIORITY_QUIET);
            webServer.status.pushoverLastOk   = r.ok;
    webServer.status.pushoverEverSent = true;
        }
    }
}

// ─────────────────────────────────────────────────────────────────────────────

void updateWebStatus() {
    webServer.status.pushoverConfigured = hasPushoverCredentials();
    webServer.status.wifiConnected = (WiFi.status() == WL_CONNECTED);
    webServer.status.rssi          = WiFi.RSSI();
    webServer.status.uptimeSec     = millis() / 1000UL;
    webServer.status.buttonDown    = (debouncedState == LOW);
    strlcpy(webServer.status.version, BUILD_VERSION, sizeof(webServer.status.version));

    IPAddress ip = WiFi.localIP();
    snprintf(webServer.status.ipAddr, sizeof(webServer.status.ipAddr),
             "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);

    switch (appState) {
        case AppState::IDLE:
            strlcpy(webServer.status.appState, "Idle",            sizeof(webServer.status.appState)); break;
        case AppState::SUMMONING:
            strlcpy(webServer.status.appState, "Summoning",       sizeof(webServer.status.appState)); break;
        case AppState::TIMED_OUT:
            strlcpy(webServer.status.appState, "Timed Out",       sizeof(webServer.status.appState)); break;
        case AppState::ACKNOWLEDGED:
            strlcpy(webServer.status.appState, "Acknowledged",    sizeof(webServer.status.appState)); break;
    }

    static const char* LED_NAMES[] = {
        "Off", "Boot Flash", "AP Mode", "Press Held",
        "Summoning", "Acknowledged", "Ack Timeout",
        "Low Battery", "WiFi Connecting", "Reboot Warning"
    };
    int idx = static_cast<int>(led.getState());
    if (idx >= 0 && idx < 10) {
        strlcpy(webServer.status.led, LED_NAMES[idx], sizeof(webServer.status.led));
    }
}

// ─────────────────────────────────────────────────────────────────────────────

bool hasPushoverCredentials() {
    return (webServer.config.pushoverAppToken[0] != '\0' &&
            webServer.config.pushoverUserKey[0]  != '\0');
}

String buildSummonMessage() {
    String msg = "Button pressed \xe2\x80\x94 someone is summoning you!";
#if BATTERY_ENABLED
    int pct = battery.readPercent();
    if (pct >= 0) {
        msg += " (Battery: " + String(pct) + "%)";
    }
#endif
    return msg;
}

// ─────────────────────────────────────────────────────────────────────────────
#if BATTERY_ENABLED
void checkBattery() {
    if (millis() - lastBatteryCheckAt < BATTERY_CHECK_MS) return;
    lastBatteryCheckAt = millis();

    int pct = battery.readPercent();
    Serial.print("[Battery] "); Serial.print(pct); Serial.println("%");

    if (pct >= 0 && pct <= LOW_BATTERY_PCT && !lowBattAlertSent &&
        hasPushoverCredentials()) {
        lowBattAlertSent = true;
        String msg = "Battery is low (" + String(pct) + "%). Please recharge.";
        SendResult r = pushover.send(DEVICE_NAME, msg, PO_PRIORITY_HIGH);
        webServer.status.pushoverLastOk   = r.ok;
    webServer.status.pushoverEverSent = true;
    }

    if (pct > LOW_BATTERY_PCT + 5) {
        lowBattAlertSent = false;
    }
}
#endif
