#include "led_controller.h"

LedController::LedController()
    : _pixel(1, LED_PIN, NEO_GRB + NEO_KHZ800),
      _state(LedState::OFF),
      _stateEnteredAt(0),
      _lastToggle(0),
      _ledOn(false)
{}

void LedController::begin() {
    _pixel.begin();
    _pixel.setBrightness(80);  // 0–255; 80 is visible without being blinding
    off();
}

void LedController::setState(LedState state) {
    _state = state;
    _stateEnteredAt = millis();
    _lastToggle = millis();
    _ledOn = false;

    // Immediately apply static states so there is no one-loop delay
    if (state == LedState::OFF) {
        off();
    } else if (state == LedState::PRESS_HELD) {
        setColor(0, 0, 255);  // solid blue while button held
    } else if (state == LedState::ACKNOWLEDGED) {
        setColor(0, 255, 0);  // solid green
    } else if (state == LedState::ACK_TIMEOUT) {
        setColor(255, 0, 0);  // solid red
    } else if (state == LedState::AP_MODE) {
        setColor(255, 0, 0);  // start on red; update() will alternate
        _ledOn = true;
    } else if (state == LedState::SUMMONING) {
        setColor(0, 0, 255);  // start on blue; update() will slow-flash
        _ledOn = true;
    } else if (state == LedState::BOOT_FLASH) {
        setColor(0, 255, 0);  // start on green; update() will flash
        _ledOn = true;
    }
}

void LedController::update() {
    unsigned long now = millis();

    switch (_state) {
        case LedState::OFF:
            // Nothing to animate; low-battery pulse is handled externally
            // by briefly calling setState(LOW_BATTERY) then back to OFF.
            break;

        case LedState::BOOT_FLASH:
            // 4 Hz (125 ms on / 125 ms off), green — wifi connecting + 5 s after
            if (now - _lastToggle >= 125UL) {
                _lastToggle = now;
                _ledOn = !_ledOn;
                if (_ledOn) {
                    setColor(0, 255, 0);
                } else {
                    off();
                }
            }
            break;

        case LedState::AP_MODE:
            // ~10 Hz (50 ms per phase), alternating red/green — config portal active
            if (now - _lastToggle >= 50UL) {
                _lastToggle = now;
                _ledOn = !_ledOn;
                if (_ledOn) {
                    setColor(255, 0, 0);  // red
                } else {
                    setColor(0, 255, 0);  // green
                }
            }
            break;

        case LedState::PRESS_HELD:
            // Solid green — set once in setState(), nothing to update
            break;

        case LedState::SUMMONING:
            // 500 ms on / 500 ms off, blue — slow flash while waiting for ack
            if (now - _lastToggle >= 500UL) {
                _lastToggle = now;
                _ledOn = !_ledOn;
                if (_ledOn) {
                    setColor(0, 0, 255);
                } else {
                    off();
                }
            }
            break;

        case LedState::ACKNOWLEDGED:
            // Solid green — set once in setState(), nothing to update
            break;

        case LedState::ACK_TIMEOUT:
            // Solid red — set once in setState(), nothing to update
            break;

        case LedState::LOW_BATTERY:
            // Quick red pulse: 150 ms on then back to OFF externally
            if (!_ledOn) {
                setColor(255, 0, 0);
                _ledOn = true;
            }
            if (now - _stateEnteredAt >= 150UL) {
                off();
                _state = LedState::OFF;
            }
            break;

        case LedState::WIFI_CONNECTING:
            // 100 ms on / 100 ms off, dim blue — reconnect only
            if (now - _lastToggle >= 100UL) {
                _lastToggle = now;
                _ledOn = !_ledOn;
                if (_ledOn) {
                    setColor(0, 50, 255);
                } else {
                    off();
                }
            }
            break;

        case LedState::REBOOT_WARN:
            // 4 Hz (125 ms on / 125 ms off), bright red — reboot imminent
            if (now - _lastToggle >= 125UL) {
                _lastToggle = now;
                _ledOn = !_ledOn;
                if (_ledOn) {
                    setColor(255, 0, 0);
                } else {
                    off();
                }
            }
            break;
    }
}

void LedController::setColor(uint8_t r, uint8_t g, uint8_t b) {
    _pixel.setPixelColor(0, _pixel.Color(r, g, b));
    _pixel.show();
}

void LedController::off() {
    _pixel.setPixelColor(0, 0);
    _pixel.show();
}
