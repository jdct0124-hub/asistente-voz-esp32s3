#include "Prefs.h"

#include <Preferences.h>

#include "../config/PantallaConfig.h"

namespace prefs {

namespace {
constexpr char kKey[] = "cfg";
constexpr char kModo[] = "tema", kAcento[] = "acento", kReposo[] = "reposo";
PrefsData s_data;
bool         s_dirty = false;
theme::Apariencia s_ap;
bool         s_dirtyAp = false;
}  // namespace

LoadResult begin() {
    Preferences p;
    s_data = PrefsData{};
    s_ap = theme::Apariencia{};
    if (!p.begin(NVS_NAMESPACE, true)) return LoadResult::FIRST_BOOT;
    s_ap.modo = (theme::Modo)p.getUChar(kModo, 0);
    s_ap.acento = p.getUChar(kAcento, 0);
    s_ap.reposo = p.getUChar(kReposo, theme::Apariencia{}.reposo);
    theme::sanitize(s_ap);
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

bool dirty() { return s_dirty || s_dirtyAp; }

bool save() {
    if (!s_dirty && !s_dirtyAp) return true;
    Preferences p;
    if (!p.begin(NVS_NAMESPACE, false)) return false;
    bool ok = true;
    if (s_dirty) {
        ok = p.putBytes(kKey, &s_data, sizeof s_data) == sizeof s_data;
        if (ok) s_dirty = false;
    }
    if (s_dirtyAp) {
        const bool okAp = p.putUChar(kModo, (uint8_t)s_ap.modo) == 1 && p.putUChar(kAcento, s_ap.acento) == 1 &&
                          p.putUChar(kReposo, s_ap.reposo) == 1;
        if (okAp) s_dirtyAp = false;
        ok = ok && okAp;
    }
    p.end();
    return ok;
}

void resetDefaults() {
    set(PrefsData{});
    setApariencia(theme::Apariencia{});
}

const theme::Apariencia& apariencia() { return s_ap; }

void setApariencia(const theme::Apariencia& a) {
    theme::Apariencia d = a;
    theme::sanitize(d);
    if (d.modo != s_ap.modo || d.acento != s_ap.acento || d.reposo != s_ap.reposo) {
        s_ap = d;
        s_dirtyAp = true;
    }
}

const char* loadResultName(LoadResult r) {
    switch (r) {
        case LoadResult::OK: return "OK (NVS)";
        case LoadResult::FIRST_BOOT: return "por defecto";
        default: return "corruptos: por defecto";
    }
}

}  // namespace prefs
