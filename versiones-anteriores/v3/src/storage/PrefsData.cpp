#include "PrefsData.h"

bool sanitize(PrefsData& s) {
    const int8_t before = s.tzHoras;
    s.tzHoras = stepTz(s.tzHoras, 0);
    return before != s.tzHoras;
}

int8_t stepTz(int8_t v, int steps) {
    using namespace limits;
    const int t = (int)v + steps;
    return (int8_t)(t < kTzMin ? kTzMin : (t > kTzMax ? kTzMax : t));
}
