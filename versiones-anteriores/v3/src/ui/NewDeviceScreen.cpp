#include <Arduino.h>
#include <ArduinoJson.h>
#include <stdio.h>
#include <string.h>

#include "../../devices.h"
#include "../../gpio_map.h"
#include "../chat/Conversation.h"
#include "../chat/Utf8Text.h"
#include "../display/Theme.h"
#include "Draw.h"
#include "Screens.h"

/*
 * NUEVO EQUIPO (v3.5): Equipos > "Agregar equipo". Tres pasos.
 *
 *   1 TIPO    6 tarjetas: LED, Bombillo, LED RGB, Tira RGB, Motor, Cortina.
 *             Las que no caben en los 8 canales PWM salen apagadas.
 *   2 NOMBRE  teclado; se propone uno libre ("Bombillo 2").
 *   3 PINES   arriba los roles del tipo (rojo / verde / azul...), debajo
 *             los GPIO que se pueden usar (gpio_map.h). Un toque pone el pin
 *             en el rol marcado; tocarlo otra vez lo quita. Los que ya usa
 *             otro equipo salen apagados con su nombre.
 *
 *   ┌──────────────────────────────────────┐
 *   │ ← Pines de «Luz sala»   paso 3 de 3  │
 *   │ [salida · 17]                        │
 *   │ [ 1 ][ 2 ][ 7 ][ 8 ][17 ][18 ]       │
 *   │ [38 ][39 ][40 ][41 ][42 ][47 ]       │
 *   │ GPIO 39: JTAG (ok si no depuras)     │
 *   │ (o) Rele activo en bajo    [✓ Crear] │
 *   └──────────────────────────────────────┘
 *
 * "Crear" llama a Devices::create con el mismo JSON que POST /api/devices,
 * asi que valida lo mismo que la web; si algo falla se ve su motivo. El tipo
 * "Personalizado" (capacidades a mano) sigue solo en la web.
 */

namespace {

constexpr int16_t W = SCREEN_W, H = SCREEN_H;
constexpr int16_t kTop = HEADER_H, kBottom = H - TAB_H;
constexpr uint32_t kToastMs = 3500;

/* paso 1 */
constexpr int kTipos = 6;   /* DT_LED .. DT_CURTAIN */
constexpr int16_t kTipoW = 96, kTipoH = 80, kTipoGap = 8;
const char* const kDesc[kTipos] = {"1 pin", "1 pin \xC2\xB7 brillo", "3 pines \xC2\xB7 color",
                                   "3 pines \xC2\xB7 color", "2 pines \xC2\xB7 velocidad", "2 rel\xC3\xA9s"};

/* paso 3 */
constexpr int16_t kRolY = kTop + 8, kRolH = 26;
constexpr int16_t kPinY = kTop + 42, kPinW = 46, kPinH = 32, kPinGap = 6, kPinX0 = (W - 6 * kPinW - 5 * kPinGap) / 2;
constexpr int16_t kInfoY = kPinY + 2 * kPinH + kPinGap + 8;
constexpr int16_t kBotY = kBottom - 38, kBotH = 30, kCrearW = 100;

/* los GPIO que se pueden asignar, en el orden de la tabla */
constexpr int kMaxPinesUI = 12;
int8_t s_pin[kMaxPinesUI];
int    s_nPin = 0;

void listaPines() {
    s_nPin = 0;
    for (size_t i = 0; i < GPIO_TABLA_N && s_nPin < kMaxPinesUI; i++)
        if (gpioAsignable(GPIO_TABLA[i].pin)) s_pin[s_nPin++] = (int8_t)GPIO_TABLA[i].pin;
}

/* el equipo que ya usa ese pin, o nullptr */
const Device* dueno(int pin) {
    for (uint8_t i = 0; i < Devices::count(); i++) {
        const Device& d = *Devices::get(i);
        for (int k = 0; k < MAX_PINS_PER_DEV; k++)
            if (d.pins[k] == pin) return &d;
    }
    return nullptr;
}

/* canales PWM que pediria el tipo con sus capacidades por defecto (= devices.cpp) */
int pwmDelTipo(int t) {
    const DevTypeInfo& ti = DEV_TYPES[t];
    if (!(ti.capsDefault & (CAP_BRIGHTNESS | CAP_SPEED | CAP_COLOR))) return 0;
    int n = 0;
    for (int i = 0; i < ti.nPins; i++) n += ti.pwmPins[i];
    return n;
}

bool tipoCabe(int t) { return Devices::pwmChannelsUsed() + pwmDelTipo(t) <= LEDC_MAX_CHANNELS; }

int16_t tipoX(int i) { return (int16_t)(kTipoGap + (i % 3) * (kTipoW + kTipoGap)); }
int16_t tipoY(int i) { return (int16_t)(kTop + kTipoGap + (i / 3) * (kTipoH + kTipoGap)); }
int16_t pinX(int i) { return (int16_t)(kPinX0 + (i % 6) * (kPinW + kPinGap)); }
int16_t pinY(int i) { return (int16_t)(kPinY + (i / 6) * (kPinH + kPinGap)); }

int16_t rolW(int n) {
    const int w = (W - 16 - (n - 1) * 6) / n;
    return (int16_t)(w > 110 ? 110 : w);
}

}  // namespace

/* ── estado ───────────────────────────────────────────────────────────── */

void NewDeviceScreen::enter(uint32_t) {
    listaPines();
    phase_ = Phase::TIPO;
    pressed_ = -1;
    toastUntil_ = 0;
    info_[0] = '\0';
    dirty_ = true;
}

void NewDeviceScreen::leave() { pressed_ = -1; }

bool NewDeviceScreen::needsRender(uint32_t now) {
    if (toastUntil_ && now >= toastUntil_) {
        toastUntil_ = 0;
        dirty_ = true;
    }
    if (phase_ == Phase::NOMBRE && now / 500 != blink_) {
        blink_ = now / 500;
        dirty_ = true;
    }
    return dirty_;
}

void NewDeviceScreen::toast(const char* msg, uint32_t now) {
    strlcpy(toast_, msg, sizeof toast_);
    toastUntil_ = now + kToastMs;
}

void NewDeviceScreen::elegirTipo(int t) {
    equipos::empezar(b_, (uint8_t)t, DEV_TYPES[t].nPins);
    const char* nombres[MAX_DEVICES];
    for (uint8_t i = 0; i < Devices::count(); i++) nombres[i] = Devices::get(i)->name;
    equipos::sugerirNombre(DEV_TYPES[t].label, nombres, Devices::count(), b_.nombre, sizeof b_.nombre);
    empezarNombre();
}

void NewDeviceScreen::empezarNombre() {
    strlcpy(buf_, b_.nombre, sizeof buf_);
    len_ = strlen(buf_);
    error_[0] = '\0';
    kb_.setLayer(kb::Layer::LETTERS);
    kb_.setShift(len_ == 0 ? kb::Shift::ONCE : kb::Shift::OFF);
    pressed_ = -1;
    phase_ = Phase::NOMBRE;
}

void NewDeviceScreen::empezarPines() {
    phase_ = Phase::PINES;
    pressed_ = -1;
    info_[0] = '\0';
}

/* ── tactil ───────────────────────────────────────────────────────────── */

void NewDeviceScreen::onDown(int16_t x, int16_t y, uint32_t now) {
    pressed_ = -1;
    if (phase_ == Phase::NOMBRE) {
        if (y >= kb_.origin()) {
            pressed_ = kb_.hit(x, y);
            if (pressed_ >= 0 && kb_.key(pressed_).action == kb::Action::BACKSPACE) {
                len_ = text::popCodepoint(buf_, len_);
                repeatAt_ = now + 450;
            }
        }
    } else if (phase_ == Phase::TIPO) {
        for (int i = 0; i < kTipos; i++)
            if (x >= tipoX(i) && x < tipoX(i) + kTipoW && y >= tipoY(i) && y < tipoY(i) + kTipoH) pressed_ = i;
    } else {
        for (int i = 0; i < s_nPin; i++)
            if (x >= pinX(i) && x < pinX(i) + kPinW && y >= pinY(i) && y < pinY(i) + kPinH) pressed_ = i;
    }
    dirty_ = true;
}

void NewDeviceScreen::onMove(int16_t x, int16_t y, uint32_t) {
    if (phase_ != Phase::NOMBRE || pressed_ < 0 || kb_.key(pressed_).action == kb::Action::BACKSPACE) return;
    const int k = kb_.hit(x, y);
    if (k >= 0 && k != pressed_ && kb_.key(k).action != kb::Action::BACKSPACE) {
        pressed_ = k;
        dirty_ = true;
    }
}

void NewDeviceScreen::onHold(uint32_t now) {
    if (phase_ != Phase::NOMBRE || pressed_ < 0 || kb_.key(pressed_).action != kb::Action::BACKSPACE) return;
    if ((int32_t)(now - repeatAt_) < 0) return;
    len_ = text::popCodepoint(buf_, len_);
    repeatAt_ = now + 80;
    dirty_ = true;
}

void NewDeviceScreen::onRelease() {
    pressed_ = -1;
    dirty_ = true;
}

void NewDeviceScreen::onTap(int16_t x, int16_t y, uint32_t now) {
    dirty_ = true;
    if (phase_ == Phase::NOMBRE) {
        tapNombre(y);
        return;
    }
    if (y < HEADER_H) {
        if (x >= 120) return;
        if (phase_ == Phase::TIPO) ui::go(ScreenId::DEVICES);
        else empezarNombre();   /* pines -> volver al nombre */
        return;
    }
    if (phase_ == Phase::TIPO) {
        for (int i = 0; i < kTipos; i++) {
            if (x < tipoX(i) || x >= tipoX(i) + kTipoW || y < tipoY(i) || y >= tipoY(i) + kTipoH) continue;
            if (!tipoCabe(i)) {
                toast("No quedan canales PWM: borra un equipo con brillo o color", now);
                return;
            }
            elegirTipo(i);
            return;
        }
        return;
    }
    tapPines(x, y, now);
}

void NewDeviceScreen::tapNombre(int16_t y) {
    if (y < kb_.origin() || pressed_ < 0 || kb_.key(pressed_).action == kb::Action::BACKSPACE) return;
    char out[8];
    switch (kb_.press(pressed_, out, sizeof out, millis())) {
        case kb::Action::CHAR:
        case kb::Action::SPACE: {
            const size_t n = strlen(out);
            if (len_ + n <= equipos::kNombre - 1) {
                memcpy(buf_ + len_, out, n + 1);
                len_ += n;
            }
            error_[0] = '\0';
            break;
        }
        case kb::Action::SEND: {
            char t[sizeof buf_];
            strlcpy(t, buf_, sizeof t);
            equipos::recortar(t);
            const char* nombres[MAX_DEVICES];
            for (uint8_t i = 0; i < Devices::count(); i++) nombres[i] = Devices::get(i)->name;
            if (!t[0]) break;
            if (!equipos::nombreLibre(t, nombres, Devices::count())) {
                strlcpy(error_, "Ya hay un equipo con ese nombre", sizeof error_);
                break;
            }
            strlcpy(b_.nombre, t, sizeof b_.nombre);
            empezarPines();
            break;
        }
        case kb::Action::HIDE: phase_ = Phase::TIPO; break;
        default: break;
    }
}

void NewDeviceScreen::tapPines(int16_t x, int16_t y, uint32_t now) {
    const DevTypeInfo& ti = DEV_TYPES[b_.tipo];
    /* roles */
    if (y >= kRolY && y < kRolY + kRolH) {
        const int16_t w = rolW(b_.nPins);
        for (int r = 0; r < b_.nPins; r++)
            if (x >= 8 + r * (w + 6) && x < 8 + r * (w + 6) + w) equipos::elegirRol(b_, r);
        info_[0] = '\0';
        return;
    }
    /* pines */
    for (int i = 0; i < s_nPin; i++) {
        if (x < pinX(i) || x >= pinX(i) + kPinW || y < pinY(i) || y >= pinY(i) + kPinH) continue;
        const int p = s_pin[i];
        if (const Device* d = dueno(p)) {
            snprintf(info_, sizeof info_, "GPIO %d ya lo usa \xC2\xAB%s\xC2\xBB", p, d->name);
            return;
        }
        const bool quitar = equipos::rolDe(b_, p) >= 0;
        equipos::tocarPin(b_, p);
        const GpioInfo* g = gpioInfo(p);
        if (quitar) snprintf(info_, sizeof info_, "GPIO %d quitado", p);
        else if (g && g->clase == GPIO_CUIDADO) snprintf(info_, sizeof info_, "GPIO %d: %s", p, g->nota);
        else info_[0] = '\0';
        return;
    }
    if (y < kBotY || y >= kBotY + kBotH) return;
    /* rele activo en bajo */
    if (x < W - kCrearW - 16) {
        b_.invertir = !b_.invertir;
        return;
    }
    /* crear */
    if (!equipos::completo(b_)) {
        snprintf(info_, sizeof info_, "Falta el pin de \xC2\xAB%s\xC2\xBB", ti.pinRoles[b_.rol]);
        return;
    }
    crear(now);
}

void NewDeviceScreen::crear(uint32_t now) {
    JsonDocument doc;
    doc["name"] = b_.nombre;
    doc["type"] = DEV_TYPES[b_.tipo].key;
    doc["invert"] = b_.invertir;
    JsonArray pa = doc["pins"].to<JsonArray>();
    for (int i = 0; i < b_.nPins; i++) pa.add(b_.pins[i]);
    String err;
    if (!Devices::create(doc.as<JsonObjectConst>(), err)) {
        toast(err.c_str(), now);
        return;
    }
    char m[120];
    snprintf(m, sizeof m, "Equipo nuevo: \xC2\xAB%s\xC2\xBB. Prueba a decir \xC2\xAB" "enciende %s\xC2\xBB", b_.nombre,
             b_.nombre);
    conversation::addSystem(m);
    snprintf(m, sizeof m, "\xC2\xAB%s\xC2\xBB creado", b_.nombre);
    DevicesScreen::anunciar(m);
    ui::go(ScreenId::DEVICES);
}

/* ── dibujo ───────────────────────────────────────────────────────────── */

void NewDeviceScreen::renderHeader(Frame& f, const char* title, const char* paso) {
    f.fillRect(0, 0, W, HEADER_H, theme::HEADER);
    draw::backArrow(f, 16, 17, theme::HEADER_TEXT);
    pui::Lienzo L = draw::lienzo(f);
    const int16_t ancho = (int16_t)pui::ancho(paso, pui::Estilo::PEQ);
    draw::text(f, 32, 8, title, theme::HEADER_TEXT, pui::Estilo::TITULO, W - 32 - ancho - 22);
    pui::textoDerecha(L, W - 12, 12, paso, theme::HEADER_SUB, pui::Estilo::PEQ);
}

void NewDeviceScreen::renderTipo(Frame& f) {
    f.fillRect(0, kTop, W, kBottom - kTop, theme::SURFACE);
    pui::Lienzo L = draw::lienzo(f);
    for (int i = 0; i < kTipos; i++) {
        const int16_t x = tipoX(i), y = tipoY(i), cx = x + kTipoW / 2;
        const bool cabe = tipoCabe(i);
        draw::card(f, x, y, kTipoW, kTipoH, 12, i == pressed_ ? theme::ROUND_BTN : theme::PAGE, cabe && i != pressed_);
        draw::circle(f, cx, y + 24, 16, cabe ? theme::ROUND_HI : theme::ROUND_BTN);
        draw::icon(f, draw::deviceIconId((uint8_t)i), cx, y + 24, cabe ? theme::SECTION : theme::ICON_OFF, 16);
        pui::textoCentrado(L, cx, y + 45, DEV_TYPES[i].label, cabe ? theme::TEXT : theme::META, pui::Estilo::MEDIO_N,
                           kTipoW - 8);
        pui::textoCentrado(L, cx, y + 62, cabe ? kDesc[i] : "sin PWM libre", theme::META, pui::Estilo::MINI,
                           kTipoW - 8);
    }
    renderHeader(f, "Nuevo equipo", "paso 1 de 3");
}

void NewDeviceScreen::renderNombre(Frame& f) {
    f.fillRect(0, HEADER_H, W, kb_.origin() - HEADER_H, theme::SURFACE);
    f.fillRect(0, 0, W, HEADER_H, theme::HEADER);
    pui::Lienzo L = draw::lienzo(f);
    draw::text(f, 12, 8, "Nombre del equipo", theme::HEADER_TEXT, pui::Estilo::TITULO);
    pui::textoDerecha(L, W - 12, 12, "paso 2 de 3", theme::HEADER_SUB, pui::Estilo::PEQ);
    draw::card(f, 8, HEADER_H + 10, W - 16, 34, 10, theme::PAGE);
    draw::icon(f, draw::deviceIconId(b_.tipo), 26, HEADER_H + 27, theme::SECTION, 16);
    const char* desde = buf_;
    while (*desde && pui::ancho(desde, pui::Estilo::MEDIO) > W - 72) pui::siguiente(desde);
    int fin = 42;
    if (len_ == 0) pui::texto(L, 42, HEADER_H + 20, "Luz de la sala", theme::PLACEHOLDER, pui::Estilo::MEDIO);
    else fin = pui::texto(L, 42, HEADER_H + 20, desde, theme::TEXT, pui::Estilo::MEDIO);
    if (blink_ % 2 == 0) f.fillRect(fin + 1, HEADER_H + 19, 2, 15, theme::CURSOR);
    if (error_[0]) pui::texto(L, 14, HEADER_H + 54, error_, theme::DANGER, pui::Estilo::PEQ_N, W - 28);
    else {
        char t[72];
        snprintf(t, sizeof t, "Por voz: \xC2\xAB" "enciende %s\xC2\xBB", len_ ? buf_ : "luz de la sala");
        pui::texto(L, 14, HEADER_H + 54, t, theme::META, pui::Estilo::PEQ, W - 28);
    }
    draw::keyboard(f, kb_, pressed_, len_ > 0);
}

void NewDeviceScreen::renderPines(Frame& f) {
    f.fillRect(0, kTop, W, kBottom - kTop, theme::SURFACE);
    pui::Lienzo L = draw::lienzo(f);
    const DevTypeInfo& ti = DEV_TYPES[b_.tipo];

    /* roles */
    const int16_t rw = rolW(b_.nPins);
    for (int r = 0; r < b_.nPins; r++) {
        const int16_t x = (int16_t)(8 + r * (rw + 6));
        const bool actual = r == b_.rol, tiene = b_.pins[r] >= 0;
        pui::rectRedondeado(L, x, kRolY, rw, kRolH, 13, tiene ? theme::TILE_ON : theme::PAGE);
        pui::marcoRedondeado(L, x, kRolY, rw, kRolH, 13, actual ? 2.0f : 1.0f, actual ? theme::SEND : theme::SWITCH_OFF);
        char t[32];
        if (tiene) snprintf(t, sizeof t, "%s \xC2\xB7 %d", ti.pinRoles[r], b_.pins[r]);
        else snprintf(t, sizeof t, "%s \xC2\xB7 \xE2\x80\x94", ti.pinRoles[r]);
        pui::textoCentrado(L, x + rw / 2, kRolY + 7, t, actual ? theme::SECTION : theme::TEXT, pui::Estilo::PEQ_N,
                           rw - 12);
    }

    /* GPIO */
    for (int i = 0; i < s_nPin; i++) {
        const int p = s_pin[i];
        const int16_t x = pinX(i), y = pinY(i);
        const int rol = equipos::rolDe(b_, p);
        const Device* d = rol >= 0 ? nullptr : dueno(p);
        const GpioInfo* g = gpioInfo(p);
        uint16_t fondo = theme::PAGE, tinta = theme::TEXT, sub = theme::META;
        const char* debajo = g && g->clase == GPIO_CUIDADO ? (p == 38 ? "LED?" : "JTAG") : "libre";
        if (rol >= 0) {
            fondo = theme::SEND;
            tinta = sub = theme::HEADER_TEXT;
            debajo = ti.pinRoles[rol];
        } else if (d) {
            fondo = theme::SURFACE;
            tinta = sub = theme::ICON_OFF;
            debajo = d->name;
        } else if (i == pressed_) {
            fondo = theme::ROUND_BTN;
        }
        pui::rectRedondeado(L, x, y, kPinW, kPinH, 8, fondo);
        if (d) pui::marcoRedondeado(L, x, y, kPinW, kPinH, 8, 1.0f, theme::DIVIDER);
        else if (rol < 0) pui::marcoRedondeado(L, x, y, kPinW, kPinH, 8, 1.0f, theme::SWITCH_OFF);
        char n[4];
        snprintf(n, sizeof n, "%d", p);
        pui::textoCentrado(L, x + kPinW / 2, y + 3, n, tinta, pui::Estilo::MEDIO_N);
        pui::textoCentrado(L, x + kPinW / 2, y + 20, debajo, sub, pui::Estilo::MINI, kPinW - 4);
    }

    /* linea de ayuda */
    char t[80];
    if (info_[0]) strlcpy(t, info_, sizeof t);
    else if (equipos::completo(b_)) strlcpy(t, "Listo. Revisa los pines y toca Crear.", sizeof t);
    else snprintf(t, sizeof t, "Toca el GPIO de \xC2\xAB%s\xC2\xBB", ti.pinRoles[b_.rol]);
    pui::texto(L, 12, kInfoY, t, info_[0] ? theme::SECTION : theme::META, pui::Estilo::PEQ, W - 24);

    /* rele + crear */
    draw::toggle(f, 12, kBotY + 6, b_.invertir);
    pui::texto(L, 54, kBotY + 2, "Rel\xC3\xA9 activo en bajo", theme::TEXT, pui::Estilo::PEQ_N, W - kCrearW - 70);
    pui::texto(L, 54, kBotY + 16, "si enciende al rev\xC3\xA9s", theme::META, pui::Estilo::MINI, W - kCrearW - 70);
    const bool listo = equipos::completo(b_);
    draw::pill(f, W - kCrearW - 8, kBotY, kCrearW, kBotH, "Crear", listo ? theme::SEND : theme::SWITCH_OFF,
               listo ? theme::HEADER_TEXT : theme::META, (int)pui::Icono::CHECK);

    char titulo[48];
    snprintf(titulo, sizeof titulo, "Pines de %s", b_.nombre);
    renderHeader(f, titulo, "paso 3 de 3");
}

void NewDeviceScreen::render(Frame& f, uint32_t) {
    switch (phase_) {
        case Phase::TIPO: renderTipo(f); break;
        case Phase::NOMBRE: renderNombre(f); break;
        case Phase::PINES: renderPines(f); break;
    }
    if (toastUntil_ && phase_ != Phase::NOMBRE) {   /* aviso flotante abajo */
        pui::Lienzo L = draw::lienzo(f);
        const int w = pui::ancho(toast_, pui::Estilo::PEQ_N) + 28;
        const int tw = w > W - 16 ? W - 16 : w;
        pui::rectRedondeado(L, (W - tw) / 2, kBottom - 40, tw, 30, 15, theme::TEXT, 235);
        pui::textoCentrado(L, W / 2, kBottom - 30, toast_, theme::PAGE, pui::Estilo::PEQ_N, tw - 20);
    }
    dirty_ = false;
}
