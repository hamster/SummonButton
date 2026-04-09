#pragma once
#include <Adafruit_NeoPixel.h>
#include "config.h"

enum class LedState {
    OFF,
    BOOT_FLASH,      // 4 Hz green flash during boot/wifi connect + 5 s after
    AP_MODE,         // ~10 Hz red/green alternating — WiFiManager portal active
    PRESS_HELD,      // solid blue while button is held down
    SUMMONING,       // slow blue flash (500 ms) while waiting for ack
    ACKNOWLEDGED,    // solid green for RESULT_DISPLAY_MS
    ACK_TIMEOUT,     // solid red for 30 s — no ack received in time
    LOW_BATTERY,     // brief red pulse overlaid on OFF
    WIFI_CONNECTING, // fast blue blink (reconnect only)
    REBOOT_WARN      // 4 Hz red flash for 5 s before reboot on long button hold
};

class LedController {
public:
    LedController();
    void begin();
    void setState(LedState state);
    LedState getState() const { return _state; }
    void update();  // call every loop() iteration

private:
    Adafruit_NeoPixel _pixel;
    LedState _state;
    unsigned long _stateEnteredAt;
    unsigned long _lastToggle;
    bool _ledOn;

    void setColor(uint8_t r, uint8_t g, uint8_t b);
    void off();
};
