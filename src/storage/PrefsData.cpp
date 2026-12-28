#include "PrefsData.h"

#include <math.h>

namespace {

float clampStep(float v, float lo, float hi, float step) {
    if (!isfinite(v)) v = lo;
    const float snapped = roundf(v / step) * step;
    /* 0.8f ya es "0.8": no cambiarlo por el 0.80000001 que da k * 0.1f */
    if (fabsf(snapped - v) > step * 1e-3f) v = snapped;
    return v < lo ? lo : (v > hi ? hi : v);
}

}  // namespace

bool sanitize(PrefsData& s) {
    const PrefsData before = s;
    using namespace limits;
    s.temperature = clampStep(s.temperature, kTempMin, kTempMax, kTempStep);
    s.topp = clampStep(s.topp, kToppMin, kToppMax, kToppStep);
    s.maxTokens = stepMaxTokens(s.maxTokens, 0);
    s.confMin = clampStep(s.confMin, kConfMin, kConfMax, kConfStep);
    s.tzHoras = s.tzHoras < kTzMin ? kTzMin : (s.tzHoras > kTzMax ? kTzMax : s.tzHoras);
    return before.temperature != s.temperature || before.topp != s.topp ||
           before.maxTokens != s.maxTokens || before.confMin != s.confMin || before.tzHoras != s.tzHoras;
}

float stepTemperature(float v, int steps) {
    using namespace limits;
    return clampStep(v + steps * kTempStep, kTempMin, kTempMax, kTempStep);
}

float stepTopp(float v, int steps) {
    using namespace limits;
    return clampStep(v + steps * kToppStep, kToppMin, kToppMax, kToppStep);
}

uint16_t stepMaxTokens(uint16_t v, int steps) {
    using namespace limits;
    int t = ((int)v + kTokStep / 2) / kTokStep * kTokStep + steps * kTokStep;
    if (t < kTokMin) t = kTokMin;
    if (t > kTokMax) t = kTokMax;
    return (uint16_t)t;
}

float stepConfMin(float v, int steps) {
    using namespace limits;
    return clampStep(v + steps * kConfStep, kConfMin, kConfMax, kConfStep);
}
