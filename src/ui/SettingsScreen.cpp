#include <Arduino.h>
#include <esp_heap_caps.h>
#include <stdio.h>

#include "../../api.h"
#include "../../config.h"
#include "../../net.h"
#include "../app/App.h"
#include "../app/Fabrica.h"
#include "../../settings.h"
#include "../../voice.h"
#include "../app/Clock.h"
#include "../app/Tiempo.h"
#include "../chat/Conversation.h"
#include "../display/Theme.h"
#include "../llm/LlmTask.h"
#include "../storage/Prefs.h"
#include "../rutinas/Rutinas.h"
#include "Draw.h"
#include "Screens.h"

/*
 * AJUSTES: lista desplazable (arrastra el dedo). Los cambios se aplican al
 * momento y se guardan en NVS al salir de la pestana. Los botones -/+
 * repiten si se mantienen pulsados. Las acciones peligrosas (borrar chat,
 * valores por defecto, reiniciar) piden un segundo toque.
 *
 * v3.3: la red WiFi se elige aqui (Red WiFi -> WifiScreen). El token de
 * wit.ai, MQTT y crear dispositivos siguen en la web: piden escribir mucho y
 * alli es mas comodo.
 */

namespace {

constexpr int16_t W = SCREEN_W, H = SCREEN_H;
constexpr int16_t kRowH = 30, kSectionH = 22;
constexpr int16_t kMinusCx = 224, kPlusCx = 294, kValueCx = 259;
constexpr int16_t kBottom = H - TAB_H;
constexpr uint32_t kRepeatDelayMs = 450, kRepeatMs = 110, kArmMs = 3000, kInfoMs = 1000;

enum class Kind : uint8_t { SECTION, STEPPER, TOGGLE, ACTION, INFO, LINK, ACCENT };
enum class Id : uint8_t {
    SEC_RED, WIFI, RUTINAS,
    SEC_TEMA, MODO, ACENTO, REPOSO, RELOJ_YA,
    SEC_LLM, USE_LLM, CONF, TEMP, TOKENS, STATS,
    SEC_VOZ, WAKE_SENS, LISTEN, RECAL,
    SEC_CHAT, AUTOCAP, ECHO, TZ, CLEAR,
    SEC_SEG, INFO_PIN, LOGOUT, FACTORY,
    SEC_SYS, CALIB, DEFAULTS, RESTART, INFO_VERSION, INFO_SERIE, INFO_MODEL, INFO_SPEED, INFO_MEM, INFO_WEB
};

struct Row {
    Id          id;
    Kind        kind;
    const char* label;
};

const Row kRows[] = {
    {Id::SEC_RED, Kind::SECTION, "CASA Y RED"},
    {Id::WIFI, Kind::LINK, "Red WiFi"},
    {Id::RUTINAS, Kind::LINK, "Rutinas"},
    {Id::SEC_TEMA, Kind::SECTION, "APARIENCIA"},
    {Id::MODO, Kind::STEPPER, "Modo noche"},
    {Id::ACENTO, Kind::ACCENT, "Color principal"},
    {Id::REPOSO, Kind::STEPPER, "Reloj en reposo"},
    {Id::RELOJ_YA, Kind::ACTION, "Ver el reloj ahora"},
#if CON_LLM
    {Id::SEC_LLM, Kind::SECTION, "JARVIS (MODELO EN LA PLACA)"},
    {Id::USE_LLM, Kind::TOGGLE, "Interpretar con el modelo"},
    {Id::CONF, Kind::STEPPER, "Confianza m\xC3\xADnima"},
    {Id::TEMP, Kind::STEPPER, "Temperatura (charla)"},
    {Id::TOKENS, Kind::STEPPER, "M\xC3\xA1x. tokens"},
    {Id::STATS, Kind::TOGGLE, "Mostrar LLM / reglas"},
#endif
    {Id::SEC_VOZ, Kind::SECTION, "VOZ"},
    {Id::WAKE_SENS, Kind::STEPPER, "Sensibilidad \"Jarvis\""},
    {Id::LISTEN, Kind::ACTION, "Escuchar ahora"},
    {Id::RECAL, Kind::ACTION, "Recalibrar micr\xC3\xB3" "fono"},
    {Id::SEC_CHAT, Kind::SECTION, "CHAT"},
    {Id::AUTOCAP, Kind::TOGGLE, "May\xC3\xBAscula autom\xC3\xA1tica"},
#if !CON_LLM
    {Id::STATS, Kind::TOGGLE, "Mostrar lo que tard\xC3\xB3"},
#endif
    {Id::ECHO, Kind::TOGGLE, "Copiar chat por serie"},
    {Id::TZ, Kind::STEPPER, "Zona horaria (UTC)"},
    {Id::CLEAR, Kind::ACTION, "Borrar chat"},
    {Id::SEC_SEG, Kind::SECTION, "SEGURIDAD"},
    {Id::INFO_PIN, Kind::INFO, "PIN para la web"},
    {Id::LOGOUT, Kind::ACTION, "Cerrar sesiones web"},
    {Id::FACTORY, Kind::ACTION, "Restablecer de f\xC3\xA1" "brica"},
    {Id::SEC_SYS, Kind::SECTION, "SISTEMA"},
    {Id::CALIB, Kind::ACTION, "Calibrar t\xC3\xA1" "ctil"},
    {Id::DEFAULTS, Kind::ACTION, "Valores por defecto"},
    {Id::RESTART, Kind::ACTION, "Reiniciar"},
    {Id::INFO_VERSION, Kind::INFO, "Versi\xC3\xB3n"},
    {Id::INFO_SERIE, Kind::INFO, "N\xC3\xBAmero de serie"},
#if CON_LLM
    {Id::INFO_MODEL, Kind::INFO, "Modelo"},
    {Id::INFO_SPEED, Kind::INFO, "\xC3\x9Altima velocidad"},
#endif
    {Id::INFO_MEM, Kind::INFO, "Memoria libre"},
    {Id::INFO_WEB, Kind::INFO, "Web"},
};
constexpr int kRowCount = sizeof kRows / sizeof kRows[0];

int16_t rowHeight(int i) { return kRows[i].kind == Kind::SECTION ? kSectionH : kRowH; }

int32_t contentHeight() {
    int32_t h = 0;
    for (int i = 0; i < kRowCount; i++) h += rowHeight(i);
    return h + 8;
}

bool toggleValue(Id id) {
    const PrefsData& s = prefs::get();
    switch (id) {
        case Id::USE_LLM: return s.useLlm;
        case Id::STATS: return s.showStats;
        case Id::AUTOCAP: return s.autoCap;
        case Id::ECHO: return s.serialEcho;
        default: return false;
    }
}

void stepperValue(Id id, char* out, size_t cap) {
    const PrefsData& s = prefs::get();
    static const char* const kSens[] = {"baja", "normal", "alta"};
    switch (id) {
        case Id::CONF: snprintf(out, cap, "%d%%", (int)(s.confMin * 100 + 0.5f)); break;
        case Id::TEMP: snprintf(out, cap, "%.1f", s.temperature); break;
        case Id::TOKENS: snprintf(out, cap, "%u", s.maxTokens); break;
        case Id::MODO: snprintf(out, cap, "%s", theme::nombreModo(prefs::apariencia().modo)); break;
        case Id::REPOSO: snprintf(out, cap, "%s", theme::nombreReposo(prefs::apariencia().reposo)); break;
        case Id::WAKE_SENS: snprintf(out, cap, "%s", kSens[cfg.wakeSens < 0 ? 0 : cfg.wakeSens > 2 ? 2 : cfg.wakeSens]); break;
        case Id::TZ: snprintf(out, cap, "%+d", s.tzHoras); break;
        default: out[0] = '\0';
    }
}

void infoValue(Id id, char* out, size_t cap) {
    const llmTask::Info& i = llmTask::info();
    switch (id) {
        case Id::INFO_VERSION:
            snprintf(out, cap, "v%s \xC2\xB7 %s%s", FW_VERSION, CON_LLM ? "con Jarvis" : "motor de reglas",
                     app::modoSeguro() ? " \xC2\xB7 MODO SEGURO" : "");
            break;
        case Id::INFO_SERIE: snprintf(out, cap, "%s", fabrica::numeroSerie()); break;
        case Id::INFO_PIN: snprintf(out, cap, "%s \xC2\xB7 %d vinculados", Api::pin(), Api::sesiones()); break;
        case Id::INFO_MODEL:
            if (i.ok) snprintf(out, cap, "%.2f M \xC2\xB7 %u KB", i.params / 1e6f, (unsigned)(i.modelBytes / 1024));
            else snprintf(out, cap, "no cargado");
            break;
        case Id::INFO_SPEED: {
            const float t = llmTask::lastTokPerSec();
            if (t > 0) snprintf(out, cap, "%.1f tok/s", t);
            else snprintf(out, cap, "-");
            break;
        }
        case Id::INFO_MEM:
            snprintf(out, cap, "PSRAM %u KB \xC2\xB7 RAM %u KB",
                     (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
                     (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
            break;
        case Id::INFO_WEB: snprintf(out, cap, "%s", Net::connected() ? Net::ip().c_str() : "sin WiFi"); break;
        default: out[0] = '\0';
    }
}

bool peligrosa(Id id) {
    return id == Id::CLEAR || id == Id::DEFAULTS || id == Id::RESTART || id == Id::LOGOUT || id == Id::FACTORY;
}

}  // namespace

void SettingsScreen::enter(uint32_t now) {
    dirty_ = true;
    pressedRow_ = armedRow_ = -1;
    infoAt_ = now;
}

void SettingsScreen::leave() {
    if (prefs::dirty() && !prefs::save()) Serial.println(F("[ajustes] ERROR al guardar en NVS"));
}

bool SettingsScreen::needsRender(uint32_t now) {
    if (armedRow_ >= 0 && vencido(now, armedUntil_)) {
        armedRow_ = -1;
        dirty_ = true;
    }
    if (now - infoAt_ >= kInfoMs) {   /* memoria, velocidad, IP */
        infoAt_ = now;
        dirty_ = true;
    }
    return dirty_;
}

int SettingsScreen::rowAt(int16_t y) const {
    if (y < HEADER_H || y >= kBottom) return -1;
    int32_t top = HEADER_H - scroll_;
    for (int i = 0; i < kRowCount; i++) {
        const int16_t h = rowHeight(i);
        if (y >= top && y < top + h) return i;
        top += h;
    }
    return -1;
}

void SettingsScreen::step(int row, int dir) {
    PrefsData s = prefs::get();
    switch (kRows[row].id) {
        case Id::REPOSO: {   /* nunca, 30 s, 1, 2, 5, 10 min */
            theme::Apariencia a = prefs::apariencia();
            const int r = (int)a.reposo + dir;
            a.reposo = (uint8_t)(r < 0 ? 0 : (r >= theme::kReposos ? theme::kReposos - 1 : r));
            prefs::setApariencia(a);
            dirty_ = true;
            return;
        }
        case Id::MODO: {   /* claro -> oscuro -> auto */
            theme::Apariencia a = prefs::apariencia();
            const int m = (int)a.modo + dir;
            a.modo = (theme::Modo)(m < 0 ? 0 : (m > 2 ? 2 : m));
            prefs::setApariencia(a);
            ui::refreshTheme();
            dirty_ = true;
            return;
        }
        case Id::CONF: s.confMin = stepConfMin(s.confMin, dir); break;
        case Id::TEMP: s.temperature = stepTemperature(s.temperature, dir); break;
        case Id::TOKENS: s.maxTokens = stepMaxTokens(s.maxTokens, dir); break;
        case Id::TZ:
            s.tzHoras = (int8_t)(s.tzHoras + dir);
            prefs::set(s);
            appClock::setTimezone(prefs::get().tzHoras);
            dirty_ = true;
            return;
        case Id::WAKE_SENS: {   /* es un ajuste de v3: settings.h + NVS "asistente" */
            const int v = cfg.wakeSens + dir;
            cfg.wakeSens = v < 0 ? 0 : (v > 2 ? 2 : v);
            Voice::setWakeSensitivity(cfg.wakeSens);
            Settings::save();
            dirty_ = true;
            return;
        }
        default: return;
    }
    prefs::set(s);
    dirty_ = true;
}

void SettingsScreen::action(int row, uint32_t now) {
    const Id id = kRows[row].id;
    PrefsData s = prefs::get();
    if (peligrosa(id) && armedRow_ != row) {
        armedRow_ = row;
        armedUntil_ = now + kArmMs;
        dirty_ = true;
        return;
    }
    armedRow_ = -1;
    switch (id) {
        case Id::USE_LLM: s.useLlm = !s.useLlm; prefs::set(s); break;
        case Id::STATS: s.showStats = !s.showStats; prefs::set(s); break;
        case Id::AUTOCAP: s.autoCap = !s.autoCap; prefs::set(s); break;
        case Id::ECHO: s.serialEcho = !s.serialEcho; prefs::set(s); break;
        case Id::LISTEN:
            if (Voice::state() != VS_OFF) Voice::listenNow();
            ui::go(ScreenId::CHAT);
            return;
        case Id::RECAL: Voice::recalibrate(); break;
        case Id::CALIB: ui::go(ScreenId::CALIB); return;
        case Id::RELOJ_YA:
            if (prefs::dirty()) prefs::save();
            ui::sleepNow();
            return;
        case Id::CLEAR: conversation::clear(); break;
        case Id::DEFAULTS: prefs::resetDefaults(); appClock::setTimezone(prefs::get().tzHoras); break;
        case Id::RESTART:
            prefs::save();
            delay(100);
            ESP.restart();
            break;
        case Id::LOGOUT: Api::cerrarSesiones(); break;
        case Id::FACTORY: fabrica::restablecer(); break;
        default: break;
    }
    dirty_ = true;
}

void SettingsScreen::onDown(int16_t x, int16_t y, uint32_t now) {
    pressedRow_ = rowAt(y);
    pressedDir_ = 0;
    if (pressedRow_ >= 0 && kRows[pressedRow_].kind == Kind::STEPPER) {
        if (abs(x - kMinusCx) <= 16) pressedDir_ = -1;
        else if (abs(x - kPlusCx) <= 16) pressedDir_ = 1;
        if (pressedDir_) {
            step(pressedRow_, pressedDir_);
            repeatAt_ = now + kRepeatDelayMs;
        }
    }
    dirty_ = true;
}

void SettingsScreen::onHold(uint32_t now) {
    if (pressedRow_ < 0 || !pressedDir_ || !vencido(now, repeatAt_)) return;
    if (kRows[pressedRow_].id == Id::WAKE_SENS || kRows[pressedRow_].id == Id::MODO) return;   /* 3 valores: sin repeticion */
    step(pressedRow_, pressedDir_);
    repeatAt_ = now + kRepeatMs;
}

void SettingsScreen::onTap(int16_t x, int16_t y, uint32_t now) {
    const int row = rowAt(y);
    if (row < 0 || row != pressedRow_) return;
    const Kind k = kRows[row].kind;
    if (k == Kind::LINK) {
        ui::go(kRows[row].id == Id::RUTINAS ? ScreenId::RUTINAS : ScreenId::WIFI);
        return;
    }
    if (k == Kind::ACCENT) {   /* circulos de derecha a izquierda, 26 px cada uno */
        const int i = theme::kAcentos - 1 - (W - 10 - x) / 26;
        if (i >= 0 && i < theme::kAcentos) {
            theme::Apariencia a = prefs::apariencia();
            a.acento = (uint8_t)i;
            prefs::setApariencia(a);
            ui::refreshTheme();
        }
        dirty_ = true;
        return;
    }
    if (k == Kind::TOGGLE || k == Kind::ACTION) action(row, now);
}

void SettingsScreen::onRelease() {
    pressedRow_ = -1;
    pressedDir_ = 0;
    dirty_ = true;
}

bool SettingsScreen::canDrag(int16_t, int16_t y) const { return y >= HEADER_H && y < kBottom; }

void SettingsScreen::onDrag(int16_t dy) {
    scroll_ -= dy;   /* dedo hacia arriba = bajar en la lista */
    if (scroll_ < 0) scroll_ = 0;
    if (scroll_ > maxScroll_) scroll_ = maxScroll_;
    pressedDir_ = 0;
    dirty_ = true;
}

void SettingsScreen::render(Frame& f, uint32_t) {
    f.fillRect(0, HEADER_H, W, kBottom - HEADER_H, theme::PAGE);
    const int32_t total = contentHeight();
    maxScroll_ = total > kBottom - HEADER_H ? total - (kBottom - HEADER_H) : 0;
    if (scroll_ > maxScroll_) scroll_ = maxScroll_;

    int32_t top = HEADER_H - scroll_;
    char value[48];
    for (int i = 0; i < kRowCount; i++) {
        const int16_t h = rowHeight(i);
        const Row& r = kRows[i];
        if (top + h > HEADER_H && top < kBottom) {
            const int16_t y = (int16_t)top;
            const bool pressed = i == pressedRow_;
            switch (r.kind) {
                case Kind::SECTION:
                    draw::text(f, 12, y + 9, r.label, theme::SECTION, pui::Estilo::PEQ_N);
                    break;
                case Kind::LINK: {   /* Red WiFi: la red actual y una flecha */
                    if (pressed) f.fillRect(0, y, W, h, theme::DIVIDER);
                    const bool rut = r.id == Id::RUTINAS;
                    const bool ok = rut || Net::connected();
                    draw::icon(f, rut ? pui::Icono::RELOJ : (ok ? pui::Icono::WIFI : pui::Icono::WIFI_OFF), 22, y + 15,
                               ok ? theme::SEND : theme::DANGER, 16);
                    draw::text(f, 38, y + 8, r.label, theme::TEXT, pui::Estilo::MEDIO);
                    if (rut) {
                        snprintf(value, sizeof value, "%d", rutinas::count());
                    } else {
                        const String red = Net::ssid();
                        snprintf(value, sizeof value, "%s", red.length() ? red.c_str() : "sin configurar");
                    }
                    pui::Lienzo L = draw::lienzo(f);
                    const int vw = pui::ancho(value, pui::Estilo::PEQ_N);
                    const int vx = W - 30 - (vw > 150 ? 150 : vw);
                    pui::texto(L, vx, y + 10, value, ok ? theme::VALUE : theme::META, pui::Estilo::PEQ_N, 150);
                    draw::icon(f, pui::Icono::ADELANTE, W - 18, y + 15, theme::META, 16);
                    break;
                }
                case Kind::ACCENT: {   /* los colores principales, el elegido con su aro */
                    draw::text(f, 12, y + 8, r.label, theme::TEXT, pui::Estilo::MEDIO, 130);
                    pui::Lienzo L = draw::lienzo(f);
                    for (int k = 0; k < theme::kAcentos; k++) {
                        const int cx = W - 23 - (theme::kAcentos - 1 - k) * 26, cy = y + 15;
                        if (k == theme::acento()) pui::anillo(L, cx, cy, 12, 2.2f, theme::TEXT);
                        pui::circulo(L, cx, cy, 9, theme::muestraAcento((uint8_t)k));
                    }
                    break;
                }
                case Kind::STEPPER:
                    draw::text(f, 12, y + 8, r.label, theme::TEXT, pui::Estilo::MEDIO, 196);
                    draw::roundButton(f, kMinusCx, y + 15, '-', pressed && pressedDir_ < 0);
                    draw::roundButton(f, kPlusCx, y + 15, '+', pressed && pressedDir_ > 0);
                    stepperValue(r.id, value, sizeof value);
                    draw::textCentered(f, kValueCx, y + 10, value, theme::VALUE, pui::Estilo::PEQ_N);
                    break;
                case Kind::TOGGLE:
                    draw::text(f, 12, y + 8, r.label, theme::TEXT, pui::Estilo::MEDIO, W - 70);
                    draw::toggle(f, W - 48, y + 6, toggleValue(r.id));
                    break;
                case Kind::ACTION: {
                    if (pressed) f.fillRect(0, y, W, h, theme::DIVIDER);
                    const char* label = armedRow_ == i ? "\xC2\xBFSeguro? Toca otra vez" : r.label;
                    draw::text(f, 12, y + 8, label, peligrosa(r.id) ? theme::DANGER : theme::TEXT, pui::Estilo::MEDIO);
                    break;
                }
                case Kind::INFO:
                    draw::text(f, 12, y + 10, r.label, theme::META);
                    infoValue(r.id, value, sizeof value);
                    draw::text(f, (int16_t)(W - 12 - draw::textWidth(value)), y + 10, value, theme::VALUE);
                    break;
            }
            if (r.kind != Kind::SECTION) f.drawFastHLine(12, y + h - 1, W - 24, theme::DIVIDER);
        }
        top += h;
    }

    f.fillRect(0, 0, W, HEADER_H, theme::HEADER);
    draw::text(f, 12, 2, "Ajustes", theme::HEADER_TEXT, pui::Estilo::TITULO);
    draw::text(f, 12, 21, "wit.ai y crear dispositivos: en la web", theme::HEADER_SUB);
    dirty_ = false;
}
