#include "Settings.h"

#include <Preferences.h>

#include "../config/Config.h"

namespace settings {

namespace {
constexpr char kKey[] = "cfg";
SettingsData s_data;
bool         s_dirty = false;
}  // namespace

LoadResult begin() {
    Preferences p;
    s_data = SettingsData{};
    if (!p.begin(NVS_NAMESPACE, true)) return LoadResult::FIRST_BOOT;
    LoadResult r = LoadResult::FIRST_BOOT;
    if (p.isKey(kKey)) {
        SettingsData d;
        const bool sized = p.getBytes(kKey, &d, sizeof d) == sizeof d;
        if (sized && d.magic == SETTINGS_MAGIC && d.version == SETTINGS_VERSION) {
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

const SettingsData& get() { return s_data; }

void set(const SettingsData& s) {
    SettingsData d = s;
    sanitize(d);
    d.magic = SETTINGS_MAGIC;
    d.version = SETTINGS_VERSION;
    const bool same = d.temperature == s_data.temperature && d.topp == s_data.topp &&
                      d.maxTokens == s_data.maxTokens && d.showStats == s_data.showStats &&
                      d.serialEcho == s_data.serialEcho && d.autoCap == s_data.autoCap;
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

void resetDefaults() { set(SettingsData{}); }

const char* loadResultName(LoadResult r) {
    switch (r) {
        case LoadResult::OK: return "OK (NVS)";
        case LoadResult::FIRST_BOOT: return "por defecto";
        default: return "corruptos: por defecto";
    }
}

}  // namespace settings
