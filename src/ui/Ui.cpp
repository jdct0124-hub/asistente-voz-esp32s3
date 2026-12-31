#include "Ui.h"

#include <Arduino.h>
#include <stdlib.h>

#include "../chat/Conversation.h"
#include "../config/PantallaConfig.h"
#include "../display/Theme.h"
#include "../../voice.h"
#include "../app/Clock.h"
#include "../display/Touch.h"
#include "../storage/Prefs.h"
#include "Draw.h"
#include "Screens.h"

namespace ui {

namespace {

constexpr int16_t kDragStartPx = 10;   /* menos que esto es temblor del panel resistivo */

ChatScreen     s_chat;
DevicesScreen  s_devices;
DeviceScreen   s_equipo;
StatusScreen   s_status;
SettingsScreen s_settings;
CalibScreen    s_calib;
QrScreen       s_qr;
WifiScreen     s_wifi;
ClockScreen    s_reloj;
RoutinesScreen s_rutinas;
NewDeviceScreen s_nuevo;
Screen*  s_screen = &s_chat;
ScreenId s_id = ScreenId::CHAT;
ScreenId s_return = ScreenId::CHAT;   /* adonde vuelve el QR */
bool     s_force = true;
uint32_t s_lastFrame = 0;
uint32_t s_temaAt = 0;
/* reposo (v3.4): ultima actividad (toque, voz, mensaje) y adonde se vuelve */
uint32_t s_activity = 0;
uint32_t s_rev = 0;
ScreenId s_beforeSleep = ScreenId::CHAT;

struct Gesture {
    bool    down = false;
    bool    dragging = false;
    bool    dragAllowed = false;
    bool    tabs = false;          /* el toque empezo en la barra de pestanas */
    int16_t startY = 0, lastX = 0, lastY = 0;
} s_g;

Screen* screenFor(ScreenId id) {
    switch (id) {
        case ScreenId::DEVICES: return &s_devices;
        case ScreenId::STATUS: return &s_status;
        case ScreenId::SETTINGS: return &s_settings;
        case ScreenId::CALIB: return &s_calib;
        case ScreenId::QR: return &s_qr;
        case ScreenId::WIFI: return &s_wifi;
        case ScreenId::RELOJ: return &s_reloj;
        case ScreenId::RUTINAS: return &s_rutinas;
        case ScreenId::NUEVO_EQUIPO: return &s_nuevo;
        case ScreenId::EQUIPO: return &s_equipo;
        default: return &s_chat;
    }
}

struct Tab {
    ScreenId    id;
    const char* label;
};
const Tab kTabs[] = {{ScreenId::CHAT, "Chat"}, {ScreenId::DEVICES, "Equipos"}, {ScreenId::STATUS, "Estado"},
                     {ScreenId::SETTINGS, "Ajustes"}};

bool enTabs(int16_t y) { return s_screen->showTabs() && y >= SCREEN_H - TAB_H; }

bool enQr(int16_t x, int16_t y) {
    const int16_t cx = s_screen->qrButtonCx();
    return cx >= 0 && y < HEADER_H && abs(x - cx) <= 13;
}

void drawTabs(Frame& f) {
    const int16_t y0 = SCREEN_H - TAB_H, w = SCREEN_W / 4;
    f.fillRect(0, y0, SCREEN_W, TAB_H, theme::PAGE);
    f.drawFastHLine(0, y0, SCREEN_W, theme::DIVIDER);
    for (int i = 0; i < 4; i++) {
        const bool on = kTabs[i].id == s_id || ((s_id == ScreenId::CALIB || s_id == ScreenId::WIFI || s_id == ScreenId::RUTINAS) && kTabs[i].id == ScreenId::SETTINGS) ||
                        ((s_id == ScreenId::NUEVO_EQUIPO || s_id == ScreenId::EQUIPO) && kTabs[i].id == ScreenId::DEVICES);
        const uint16_t c = on ? theme::SEND : theme::META;
        const int16_t cx = i * w + w / 2;
        if (on) f.fillRoundRect(cx - 18, y0 + 3, 36, 14, 7, theme::ROUND_HI);
        draw::tabIcon(f, i, cx, y0 + 10, c, on ? theme::ROUND_HI : theme::PAGE);
        draw::tinyCentered(f, cx, y0 + 25, kTabs[i].label, c);
    }
}

void handleTouch(uint32_t now) {
    touch::Event e;
    const bool evento = touch::poll(e);
    if (evento) s_activity = now;
    if (!evento) {
        if (s_g.down && !s_g.dragging) s_screen->onHold(now);
        return;
    }
    if (e.down) {
        if (s_g.tabs) return;
        if (!s_g.down) {
            s_g = Gesture{};
            if (enQr(e.x, e.y)) {   /* el icono del QR tambien lo atiende Ui */
                go(ScreenId::QR);
                s_g.down = s_g.tabs = true;
                return;
            }
            if (enTabs(e.y)) {   /* las pestanas las atiende Ui, no la pantalla */
                go(kTabs[e.x * 4 / SCREEN_W].id);
                s_g.down = s_g.tabs = true;
                return;
            }
            s_g.down = true;
            s_g.startY = s_g.lastY = e.y;
            s_g.lastX = e.x;
            s_g.dragAllowed = s_screen->canDrag(e.x, e.y);
            s_screen->onDown(e.x, e.y, now);
            return;
        }
        if (s_g.dragAllowed && !s_g.dragging && abs(e.y - s_g.startY) >= kDragStartPx) {
            s_g.dragging = true;
            s_screen->onDrag((int16_t)(e.y - s_g.startY));
        } else if (s_g.dragging) {
            s_screen->onDrag((int16_t)(e.y - s_g.lastY));
        } else {
            s_screen->onMove(e.x, e.y, now);
            s_screen->onHold(now);
        }
        s_g.lastX = e.x;
        s_g.lastY = e.y;
        return;
    }
    if (e.tap) {
        if (s_g.tabs) {
            s_g = Gesture{};
            return;
        }
        if (!s_g.dragging) s_screen->onTap(s_g.lastX, s_g.lastY, now);
        s_screen->onRelease();
        s_g = Gesture{};
    }
}

}  // namespace

/* Aplica el tema guardado (y, en automatico, el de la hora). Si cambia, se
 * repinta la pantalla entera: todos los colores salen de theme::. */
void temaAlDia(bool forzar) {
    const theme::Apariencia& a = prefs::apariencia();
    const bool oscuro = theme::esOscuro(a.modo, appClock::minuteOfDay());
    if (!forzar && oscuro == theme::oscuro() && a.acento == theme::acento()) return;
    theme::aplicar(oscuro, a.acento);
    frame().invalidate();
    s_force = true;
}

void refreshTheme() { temaAlDia(false); }

/* Reposo: sin actividad durante el tiempo de Ajustes, el reloj. La voz o un
 * mensaje nuevo despiertan en el chat; un toque, en la pantalla de antes. */
void reposo(uint32_t now) {
    const uint32_t rev = conversation::log().revision();
    const VoiceState vs = Voice::state();
    const bool voz = vs == VS_LISTENING || vs == VS_RECORDING || vs == VS_THINKING || vs == VS_EXECUTING;
    bool tuyo = false;   /* un mensaje tuyo (o su respuesta); los avisos del sistema no despiertan */
    if (rev != s_rev) {
        s_rev = rev;
        const chat::Log& l = conversation::log();
        tuyo = l.count() > 0 && l.at(l.count() - 1).author != chat::Author::SYSTEM;
    }
    if (tuyo || voz) {
        s_activity = now;
        if (s_id == ScreenId::RELOJ) go(ScreenId::CHAT);
        return;
    }
    if (s_id == ScreenId::RELOJ || s_id == ScreenId::CALIB || s_id == ScreenId::QR || s_g.down) return;
    const uint32_t seg = theme::segundosReposo(prefs::apariencia().reposo);
    if (seg && now - s_activity >= seg * 1000UL) sleepNow();
}

void sleepNow() {
    if (s_id == ScreenId::RELOJ) return;
    s_beforeSleep = s_id;
    go(ScreenId::RELOJ);
}

void wake() {
    s_activity = millis();
    go(s_beforeSleep == ScreenId::RELOJ ? ScreenId::CHAT : s_beforeSleep);
}

void begin() {
    temaAlDia(true);
    s_activity = millis();
    s_rev = conversation::log().revision();
    s_screen->enter(millis());
    s_force = true;
}

void go(ScreenId id) {
    Screen* next = screenFor(id);
    if (next == s_screen) return;
    if (id == ScreenId::QR) s_return = s_id;
    s_screen->leave();
    s_screen = next;
    s_id = id;
    s_g = Gesture{};
    s_screen->enter(millis());
    s_force = true;
}

void back() { go(s_return == ScreenId::QR ? ScreenId::CHAT : s_return); }

ScreenId current() { return s_id; }

void requestRender() { s_force = true; }

void injectTap(int16_t x, int16_t y) {
    const uint32_t now = millis();
    s_activity = now;
    if (enQr(x, y)) {
        go(ScreenId::QR);
        return;
    }
    if (enTabs(y)) {
        go(kTabs[x * 4 / SCREEN_W].id);
        return;
    }
    Screen* target = s_screen;
    target->onDown(x, y, now);
    target->onTap(x, y, now);
    s_screen->onRelease();
    s_force = true;
}

void loop() {
    const uint32_t now = millis();
    if (now - s_temaAt >= 10000) {   /* modo automatico: noche de 19:00 a 07:00 */
        s_temaAt = now;
        temaAlDia(false);
    }
    if (!s_screen->rawTouch()) handleTouch(now);
    reposo(now);
    s_screen->update(now);
    /* mientras Jarvis piensa, menos fotogramas: la pantalla y el modelo comparten la PSRAM
     * (medido en esp32s3_llm_chat: 22 tok/s sin dibujar, 7 tok/s dibujando a 25 FPS) */
    const uint32_t minMs = conversation::generating() ? 120 : UI_MIN_FRAME_MS;
    if (now - s_lastFrame < minMs) return;
    if (!s_force && !s_screen->needsRender(now)) return;
    Frame& f = frame();
    s_screen->render(f, now);
    if (s_screen->showTabs()) drawTabs(f);
    if (s_screen->qrButtonCx() >= 0) draw::qrIcon(f, s_screen->qrButtonCx(), HEADER_H / 2, theme::HEADER_TEXT);
    f.present();
    s_force = false;
    s_lastFrame = now;
}

}  // namespace ui
