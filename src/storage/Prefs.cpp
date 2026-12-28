#include "Prefs.h"

#include <Preferences.h>

#include "../config/PantallaConfig.h"

namespace prefs {

namespace {
constexpr char kKey[] = "cfg";
PrefsData s_data;
bool         s_dirty = false;
}  // namespace

LoadResult begin() {
    Preferences p;
    s_data = PrefsData{};
    if (!p.begin(NVS_NAMESPACE, true)) return LoadResult::FIRST_BOOT;
    LoadResult r = LoadResult::FIRST_BOOT;
    if (p.isKey(kKey)) {
        PrefsData d;
        const bool sized = p.getBytes(kKey, &d, sizeof d) == sizeof d;
        if (sized && d.magic == PREFS_MAGIC && d.version == PREFS_VERSION) {
            sanitize(d);
            s_data = d;
            r = LoadResult::OK;
        } else {
            r = LoadResult::RESET_BAD_DATA;
        }
    }
    p.end();
    return r;
}

const PrefsData& get() { return s_data; }

void set(const PrefsData& s) {
    PrefsData d = s;
    sanitize(d);
    d.magic = PREFS_MAGIC;
    d.version = PREFS_VERSION;
    const bool same = d.temperature == s_data.temperature && d.topp == s_data.topp &&
                      d.maxTokens == s_data.maxTokens && d.confMin == s_data.confMin &&
                      d.useLlm == s_data.useLlm && d.showStats == s_data.showStats &&
                      d.serialEcho == s_data.serialEcho && d.autoCap == s_data.autoCap &&
                      d.tzHoras == s_data.tzHoras;
    if (!same) {
        s_data = d;
        s_dirty = true;
    }
}

bool dirty() { return s_dirty; }

bool save() {
    if (!s_dirty) return true;
    Preferences p;
    if (!p.begin(NVS_NAMESPACE, false)) return false;
    const bool ok = p.putBytes(kKey, &s_data, sizeof s_data) == sizeof s_data;
    p.end();
    if (ok) s_dirty = false;
    return ok;
}

void resetDefaults() { set(PrefsData{}); }

const char* loadResultName(LoadResult r) {
    switch (r) {
        case LoadResult::OK: return "OK (NVS)";
        case LoadResult::FIRST_BOOT: return "por defecto";
        default: return "corruptos: por defecto";
    }
}

}  // namespace prefs
