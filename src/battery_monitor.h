#pragma once
#include <Arduino.h>

class BatteryMonitor {
public:
    // Read the current battery voltage from ADC and return percentage 0–100.
    // Returns -1 if the reading looks invalid.
    int readPercent();

    // Return the raw voltage (V) from the last readPercent() call.
    float lastVoltage() const { return _lastVoltage; }

private:
    float _lastVoltage = 0.0f;
};
