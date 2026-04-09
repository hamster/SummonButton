#pragma once
#include <Arduino.h>
#include <ESP8266WebServer.h>

// ─── In-memory ring-buffer log ────────────────────────────────────────────────
#define LOG_ENTRIES   30
#define LOG_ENTRY_LEN 96

// Append a message (also prints to Serial).  Prepends uptime seconds.
// Safe to call from anywhere in the firmware.
void appLog(const char* msg);
inline void appLog(const String& msg) { appLog(msg.c_str()); }

// ─── Status snapshot ──────────────────────────────────────────────────────────
// Written by main.cpp every loop; read by the web server on each API request.
struct AppStatus {
    bool          wifiConnected;
    int           rssi;
    char          ipAddr[16];      // "255.255.255.255\0"
    bool          buttonDown;      // true = currently pressed (debounced)
    bool          pushoverLastOk;      // result of most recent Pushover send
    bool          pushoverEverSent;    // false until first send attempt
    bool          watchdogLastOk;      // result of most recent healthchecks ping
    bool          watchdogEverPinged;  // false until first ping attempt
    bool          ackReceived;         // true if current/last summon was acked
    bool          ackPending;          // true while waiting for ack
    bool          pushoverConfigured;  // false if app token or user key is empty
    unsigned long uptimeSec;
    char          appState[20];    // "Idle" | "Summoning" | "Ack Timeout" | "Acknowledged"
    char          led[24];         // human-readable LED state
    char          version[16];     // BUILD_VERSION string
};

// ─── Runtime configuration ────────────────────────────────────────────────────
// Loaded from LittleFS on boot; written back when the config tab POSTs.
// All fields are fixed-size — no heap allocation.
struct RuntimeConfig {
    char pushoverAppToken[36];
    char pushoverUserKey[36];
    char watchdogUrl[129];
    char wifiSSID[65];
    char wifiPassword[65];
    bool debugMode;   // if true, web portal never times out and WiFi stays awake
};

// ─── Web server ───────────────────────────────────────────────────────────────
class SummonWebServer {
public:
    SummonWebServer();

    // Call once in setup() after Serial and led.begin()
    void begin();

    // Call every loop() iteration
    void handle();

    AppStatus     status;           // main.cpp writes here each loop
    RuntimeConfig config;           // main.cpp reads credentials from here

    bool          restartRequested;      // set true when POST /api/config succeeds
    bool          factoryResetRequested; // set true when POST /api/factory-reset succeeds
    unsigned long otaKeepAwakeUntil;   // millis() deadline while OTA tab is open
                                       // (0 = not active)

    // Load config from LittleFS (falls back to compile-time defaults).
    // Returns false only if LittleFS itself fails to mount.
    bool loadConfig();

private:
    ESP8266WebServer _server;
    bool             _fsOk;

    bool saveConfig();

    void handleRoot();
    void handleApiStatus();
    void handleApiLog();
    void handleApiConfigGet();
    void handleApiConfigPost();
    void handleApiFactoryReset();
    void handleOtaKeepAwake();
    void handleUpdate();        // called after upload finishes
    void handleUpdateUpload();  // called for each incoming chunk
};
