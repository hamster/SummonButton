#include "battery_monitor.h"
#include "config.h"

int BatteryMonitor::readPercent() {
    // Average 8 samples to reduce ADC noise
    int raw = 0;
    for (int i = 0; i < 8; i++) {
        raw += analogRead(BATTERY_PIN);
        delay(2);
    }
    raw /= 8;

    // Convert ADC value to battery voltage.
    // D1 Mini A0 full scale = BATTERY_ADC_VREF (3.2V).
    // External voltage divider ratio = 220/(100+220) = 0.6875.
    // So: Vbat = Vadc / 0.6875 = Vadc * BATTERY_DIVIDER_RATIO
    float vadc = (raw / 1023.0f) * BATTERY_ADC_VREF;
    _lastVoltage = vadc * BATTERY_DIVIDER_RATIO;

    // Sanity check — if voltage is way outside LiPo range, something is wrong
    if (_lastVoltage < 2.5f || _lastVoltage > 4.5f) {
        return -1;
    }

    // Map BATTERY_VOLT_EMPTY → 0%, BATTERY_VOLT_FULL → 100%
    float pct = (_lastVoltage - BATTERY_VOLT_EMPTY) /
                (BATTERY_VOLT_FULL - BATTERY_VOLT_EMPTY) * 100.0f;

    if (pct < 0.0f) pct = 0.0f;
    if (pct > 100.0f) pct = 100.0f;

    return (int)pct;
}
