#include "Clock.h"

#include <Arduino.h>
#include <stdio.h>

namespace appClock {

namespace {
int32_t s_offsetMin = 0;   /* minuto del dia cuando millis() valia 0 */
}

uint16_t minuteOfDay() {
    const int32_t m = (int32_t)(millis() / 60000UL) + s_offsetMin;
    return (uint16_t)(((m % 1440) + 1440) % 1440);
}

void set(uint8_t hour, uint8_t minute) {
    const int32_t now = (int32_t)(millis() / 60000UL);
    s_offsetMin = ((hour % 24) * 60 + (minute % 60) - now) % 1440;
}

void addMinutes(int delta) { s_offsetMin = (s_offsetMin + delta) % 1440; }

void format(uint16_t minute, char* out) {
    const unsigned h = (minute / 60) % 24, m = minute % 60;
    out[0] = (char)('0' + h / 10);
    out[1] = (char)('0' + h % 10);
    out[2] = ':';
    out[3] = (char)('0' + m / 10);
    out[4] = (char)('0' + m % 10);
    out[5] = '\0';
}

}  // namespace appClock
