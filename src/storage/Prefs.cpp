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

/* Lee un espacio NVS. false si no tiene el bloque "cfg". */
bool leer(const char* ns, PrefsData& d, theme::Apariencia& ap, bool& valido) {
    Preferences p;
    if (!p.begin(ns, true)) return false;
    const bool hay = p.isKey(kKey);
    if (hay) {
        uint8_t blob[64];
        const size_t n = p.getBytesLength(kKey);
        valido = n <= sizeof blob && p.getBytes(kKey, blob, n) == n && migrate(blob, n, d);
        ap.modo = (theme::Modo)p.getUChar(kModo, 0);
        ap.acento = p.getUChar(kAcento, 0);
        ap.reposo = p.getUChar(kReposo, theme::Apariencia{}.reposo);
        theme::sanitize(ap);
    }
    p.end();
    return hay;
}

}  // namespace

LoadResult begin() {
    s_data = PrefsData{};
    s_ap = theme::Apariencia{};
    PrefsData d;
    theme::Apariencia ap;
    bool valido = false;
    bool legado = false;
    if (!leer(NVS_NAMESPACE, d, ap, valido)) {
        /* v5: la v4 guardaba en otro espacio; se copia al nuevo en el primer save() */
        if (!leer(NVS_LEGACY_NS_V4, d, ap, valido)) return LoadResult::FIRST_BOOT;
        legado = true;
    }
    s_ap = ap;
    if (!valido) return LoadResult::RESET_BAD_DATA;
    s_data = d;
    s_dirty = s_dirtyAp = legado;
    return LoadResult::OK;
}

const PrefsData& get() { return s_data; }

void set(const PrefsData& s) {
    PrefsData d = s;
    sanitize(d);
    d.magic = PREFS_MAGIC;
    d.version = PREFS_VERSION;
    if (!iguales(d, s_data)) {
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
