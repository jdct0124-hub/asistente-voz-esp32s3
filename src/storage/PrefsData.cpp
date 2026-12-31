#include "PrefsData.h"

#include <math.h>
#include <string.h>

namespace {

/* Los formatos de antes, tal cual los escribia cada version (mismo compilador). */
struct PrefsV3 {   /* "P3", v3.0..v3.5 */
    uint16_t magic;
    uint8_t  version;
    bool     showMs, serialEcho, autoCap;
    int8_t   tzHoras;
};
struct PrefsV4 {   /* "JV", v4.0..v4.3 */
    uint16_t magic;
    uint8_t  version;
    float    temperature, topp;
    uint16_t maxTokens;
    float    confMin;
    bool     useLlm, showStats, serialEcho, autoCap;
    int8_t   tzHoras;
};
constexpr uint16_t kMagicV3 = 0x5033, kMagicV4 = 0x4A56;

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

int8_t stepTz(int8_t v, int steps) {
    using namespace limits;
    const int t = (int)v + steps;
    return (int8_t)(t < kTzMin ? kTzMin : (t > kTzMax ? kTzMax : t));
}

bool migrate(const void* blob, size_t len, PrefsData& out) {
    PrefsData d;
    uint16_t magic = 0;
    if (!blob || len < sizeof magic) return false;
    memcpy(&magic, blob, sizeof magic);
    if (magic == PREFS_MAGIC && len == sizeof(PrefsData)) {
        memcpy(&d, blob, sizeof d);
        if (d.version != PREFS_VERSION) return false;
    } else if (magic == kMagicV4 && len == sizeof(PrefsV4)) {
        PrefsV4 o;
        memcpy(&o, blob, sizeof o);
        d.temperature = o.temperature;
        d.topp = o.topp;
        d.maxTokens = o.maxTokens;
        d.confMin = o.confMin;
        d.useLlm = o.useLlm;
        d.showStats = o.showStats;
        d.serialEcho = o.serialEcho;
        d.autoCap = o.autoCap;
        d.tzHoras = o.tzHoras;
    } else if (magic == kMagicV3 && len == sizeof(PrefsV3)) {
        PrefsV3 o;
        memcpy(&o, blob, sizeof o);
        d.showStats = o.showMs;
        d.serialEcho = o.serialEcho;
        d.autoCap = o.autoCap;
        d.tzHoras = o.tzHoras;
    } else {
        return false;
    }
    d.magic = PREFS_MAGIC;
    d.version = PREFS_VERSION;
    sanitize(d);
    out = d;
    return true;
}

bool iguales(const PrefsData& a, const PrefsData& b) {
    return a.temperature == b.temperature && a.topp == b.topp && a.maxTokens == b.maxTokens &&
           a.confMin == b.confMin && a.useLlm == b.useLlm && a.showStats == b.showStats &&
           a.serialEcho == b.serialEcho && a.autoCap == b.autoCap && a.tzHoras == b.tzHoras;
}
