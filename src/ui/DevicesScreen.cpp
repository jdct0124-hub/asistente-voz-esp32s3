#include <Arduino.h>
#include <stdio.h>

#include "../../devices.h"
#include "../../net.h"
#include "../app/Avisos.h"
#include "../chat/Conversation.h"
#include "../rutinas/Rutinas.h"
#include "../display/Theme.h"
#include "Draw.h"
#include "Screens.h"

/*
 * EQUIPOS (v3.3): lo mismo que la pestana "Dispositivos" de la web, como
 * cuadricula de tarjetas.
 *
 *   ┌──────────────────────────────────────┐
 *   │ Equipos               2 de 3 activos │
 *   │ ┌────────────────┐ ┌────────────────┐│  toque en la tarjeta = encender /
 *   │ │ (o)          › │ │ (o)            ││  apagar; toque en › o mantener
 *   │ │ Lampara        │ │ Ventilador     ││  pulsado = detalle
 *   │ │ Encendida · 40%│ │ Apagado        ││
 *   │ │ ▬▬▬▬▬▬──────── │ │                ││  barra = brillo / velocidad / posicion
 *   │ └────────────────┘ └────────────────┘│
 *   └──────────────────────────────────────┘
 *
 *   Detalle: boton de encendido grande a la izquierda; a la derecha el
 *   deslizador (se aplica en vivo), los colores (circulos de 26 px, 2 filas
 *   de 6) y, en motores y cortinas, Sentido y Parar.
 *
 * Encima de las tarjetas, si hay rutinas, una fila de pildoras: un toque
 * ejecuta la rutina (v3.4).
 *
 * Tras las tarjetas, "Agregar equipo" abre Nuevo equipo (v3.5). En el
 * detalle, "Borrar" pide un segundo toque.
 *
 * Los cambios van por Devices::set*, igual que POST /api/devices/{id}/state:
 * se aplican al GPIO, se guardan solos (devices.json, con retardo) y se
 * publican por MQTT al soltar. Cambiar los pines de uno ya creado sigue en
 * la web.
 */

namespace {

constexpr int16_t W = SCREEN_W, H = SCREEN_H;
constexpr int16_t kTop = HEADER_H, kBottom = H - TAB_H;
constexpr int16_t kGap = 8;
constexpr int16_t kTileW = (W - 3 * kGap) / 2;   /* 148 */
constexpr int16_t kTileH = 78;
constexpr int16_t kDetailZone = 40;              /* esquina de arriba a la derecha: abre el detalle */
constexpr uint32_t kLongPressMs = 550, kLiveMs = 120, kFlashMs = 2500, kArmMs = 3000;
constexpr int16_t kStripH = 40;   /* fila de rutinas */

/* detalle */
constexpr int16_t kPowerCx = 52, kPowerCy = kTop + 62, kPowerR = 30;
constexpr int16_t kRightX = 108, kRightW = W - kRightX - 12;
constexpr int16_t kSliderY = kTop + 26;
constexpr int16_t kSwatchY = kTop + 80, kSwatchStep = 34, kSwatchR = 13;
constexpr int16_t kBtnY = kBottom - 40, kBtnH = 30;
constexpr int16_t kDelX = 12, kDelW = 84;   /* Borrar, bajo el boton de encendido */

struct Swatch {
    uint8_t r, g, b;
};
/* los mismos valores que colors.h */
const Swatch kColores[] = {{255, 0, 0},   {255, 90, 0},  {255, 200, 0},   {0, 255, 0},     {0, 255, 255},   {0, 0, 255},
                           {128, 0, 255}, {255, 105, 180}, {255, 0, 255}, {255, 190, 120}, {200, 220, 255}, {255, 255, 255}};
constexpr int kNColores = sizeof kColores / sizeof kColores[0];
constexpr int kPorFila = 6;

bool encendido(const Device& d) { return d.type == DT_CURTAIN ? d.position > 0 : d.on; }

/* que regula el deslizador de este dispositivo (0 = ninguno) */
uint8_t capNivel(const Device& d) {
    if (d.caps & CAP_BRIGHTNESS) return CAP_BRIGHTNESS;
    if (d.caps & CAP_SPEED) return CAP_SPEED;
    if (d.caps & CAP_POSITION) return CAP_POSITION;
    return 0;
}

int nivel(const Device& d) {
    switch (capNivel(d)) {
        case CAP_BRIGHTNESS: return d.brightness;
        case CAP_SPEED: return d.speed;
        case CAP_POSITION: return d.position;
        default: return -1;
    }
}

/* tiene algo mas que encender y apagar: merece detalle */
bool tieneDetalle(const Device& d) { return (d.caps & ~CAP_POWER) != 0; }

void estadoTexto(const Device& d, char* out, size_t n) {
    if (d.type == DT_CURTAIN) {
        if (d.position == 0) snprintf(out, n, "Cerrada");
        else if (d.position >= 100) snprintf(out, n, "Abierta");
        else snprintf(out, n, "Abierta \xC2\xB7 %u%%", d.position);
        return;
    }
    if (!d.on) { snprintf(out, n, "Apagado"); return; }
    const int v = nivel(d);
    if (v >= 0) snprintf(out, n, "Encendido \xC2\xB7 %d%%", v);
    else snprintf(out, n, "Encendido");
}

void publicar(const Device& d) {
    const int v = nivel(d);
    Net::mqttPublishDevice(d.name, d.on, v >= 0 ? v : 100);
}

void alternar(Device& d) {
    if (d.type == DT_CURTAIN) Devices::setPosition(d, d.position > 0 ? 0 : 100);
    else Devices::setPower(d, !d.on);
    publicar(d);
}

void aplicarNivel(Device& d, int v) {
    switch (capNivel(d)) {
        case CAP_BRIGHTNESS: Devices::setBrightness(d, v); break;
        case CAP_SPEED: Devices::setSpeed(d, v); break;
        case CAP_POSITION: Devices::setPosition(d, v); break;
    }
}

uint16_t colorDe(const Device& d) { return rgb565(d.r, d.g, d.b); }

/* un color muy claro (blanco, amarillo) necesita el icono oscuro encima */
bool esClaro(const Device& d) { return (54 * d.r + 183 * d.g + 19 * d.b) / 256 > 170; }

int16_t strip() { return rutinas::count() ? kStripH : 0; }

/* tarjetas: los equipos y, si cabe otro, "Agregar equipo" al final */
bool puedeAgregar() { return Devices::count() < MAX_DEVICES; }
int  nTarjetas() { return Devices::count() + (puedeAgregar() ? 1 : 0); }

char     s_aviso[40] = "";
uint32_t s_avisoHasta = 0;
int16_t tileX(int i) { return (int16_t)(kGap + (i % 2) * (kTileW + kGap)); }
int32_t tileY(int i, int32_t scroll) { return kTop + kGap + strip() + (i / 2) * (kTileH + kGap) - scroll; }

}  // namespace

void DevicesScreen::anunciar(const char* msg) {
    strlcpy(s_aviso, msg, sizeof s_aviso);
    s_avisoHasta = millis() + kFlashMs;
}

void DevicesScreen::enter(uint32_t) {
    detail_ = -1;
    pressed_ = -1;
    armedDel_ = false;
    if (s_avisoHasta) {   /* lo dejo Nuevo equipo */
        strlcpy(flash_, s_aviso, sizeof flash_);
        flashUntil_ = s_avisoHasta;
        s_avisoHasta = 0;
    }
    dirty_ = true;
}

bool DevicesScreen::needsRender(uint32_t now) {
    /* los dispositivos tambien cambian por voz o por la web: se mira 2 veces por segundo */
    if (now - lastPoll_ >= 500) {
        lastPoll_ = now;
        uint32_t h = Devices::count();
        for (uint8_t i = 0; i < Devices::count(); i++) {
            const Device& d = *Devices::get(i);
            h = h * 31 + d.id + d.on * 7 + d.brightness * 11 + d.position * 13 + d.speed * 17 + d.r + d.g * 3 + d.b * 5 + d.dir;
        }
        if (h != hash_) {
            hash_ = h;
            dirty_ = true;
        }
    }
    if (rutinas::revision() != rutRev_) {
        rutRev_ = rutinas::revision();
        dirty_ = true;
    }
    if (flashUntil_ && now >= flashUntil_) {
        flashUntil_ = 0;
        dirty_ = true;
    }
    if (armedDel_ && now >= armedUntil_) {
        armedDel_ = false;
        dirty_ = true;
    }
    return dirty_;
}

Device* DevicesScreen::detailDevice() const {
    if (detail_ < 0) return nullptr;
    for (uint8_t i = 0; i < Devices::count(); i++)
        if (Devices::get(i)->id == detail_) return Devices::get(i);
    return nullptr;
}

int DevicesScreen::rowAt(int16_t x, int16_t y) const {
    if (y < kTop || y >= kBottom) return -1;
    for (int i = 0; i < nTarjetas(); i++) {
        const int32_t ty = tileY(i, scroll_);
        const int16_t tx = tileX(i);
        if (x >= tx && x < tx + kTileW && y >= ty && y < ty + kTileH) return i;
    }
    return -1;
}

void DevicesScreen::onDown(int16_t x, int16_t y, uint32_t now) {
    downAt_ = now;
    downX_ = x;
    downY_ = y;
    longFired_ = false;
    Device* d = detailDevice();
    sliding_ = d && capNivel(*d) && x >= kRightX - 8 && y >= kSliderY - 4 && y < kSliderY + 28;
    if (sliding_) onMove(x, y, now);
    pressed_ = d ? -1 : rowAt(x, y);
    dirty_ = true;
}

void DevicesScreen::onMove(int16_t x, int16_t, uint32_t now) {
    if (!sliding_) return;
    int v = (x - kRightX - 8) * 100 / (kRightW - 16);
    v = v < 0 ? 0 : (v > 100 ? 100 : v);
    if (v != slideValue_) {
        slideValue_ = v;
        dirty_ = true;
    }
    /* en vivo: se ve la luz cambiar mientras se arrastra (el guardado ya va con retardo) */
    Device* d = detailDevice();
    if (d && slideValue_ >= 0 && now - lastLive_ >= kLiveMs) {
        lastLive_ = now;
        aplicarNivel(*d, slideValue_);
    }
}

void DevicesScreen::onHold(uint32_t now) {
    /* mantener pulsada una tarjeta abre su detalle */
    if (detail_ >= 0 || pressed_ < 0 || pressed_ >= Devices::count() || longFired_ || now - downAt_ < kLongPressMs)
        return;
    longFired_ = true;
    detail_ = Devices::get(pressed_)->id;
    pressed_ = -1;
    dirty_ = true;
}

void DevicesScreen::onRelease() {
    Device* d = detailDevice();
    if (sliding_ && d && slideValue_ >= 0) {
        aplicarNivel(*d, slideValue_);
        publicar(*d);
    }
    sliding_ = false;
    slideValue_ = -1;
    pressed_ = -1;
    dirty_ = true;
}

void DevicesScreen::onTap(int16_t x, int16_t y, uint32_t) {
    dirty_ = true;
    if (longFired_) return;   /* ya abrio el detalle al mantener */
    Device* d = detailDevice();
    if (!d) {
        const int32_t sy = kTop + 8 - scroll_;   /* la fila de rutinas */
        if (strip() && y >= sy && y < sy + 30) {
            for (int k = 0; k < nPills_; k++)
                if (x >= pillX_[k] && x < pillX_[k] + pillW_[k]) {
                    const rutinas::Resultado r = rutinas::ejecutar(pillRut_[k], "desde Equipos");
                    conversation::addSystem(r.resumen);
                    snprintf(flash_, sizeof flash_, "Rutina %s %d/%d", r.hechas == r.total ? "\xE2\x9C\x93" : "\xE2\x9C\x97", r.hechas, r.total);
                    flashUntil_ = millis() + kFlashMs;
                    return;
                }
            return;
        }
        const int i = rowAt(x, y);
        if (i < 0) return;
        if (i >= Devices::count()) {   /* Agregar equipo */
            ui::go(ScreenId::NUEVO_EQUIPO);
            return;
        }
        Device& dv = *Devices::get(i);
        const int32_t ty = tileY(i, scroll_);
        const bool esquina = x >= tileX(i) + kTileW - kDetailZone && y < ty + kDetailZone;
        if (esquina && tieneDetalle(dv)) detail_ = dv.id;
        else alternar(dv);
        return;
    }
    if (y < HEADER_H) {   /* flecha atras */
        if (x < 120) detail_ = -1;
        armedDel_ = false;
        return;
    }
    if (y >= kBtnY && y < kBtnY + kBtnH && x >= kDelX && x < kDelX + kDelW) {   /* Borrar */
        if (!armedDel_) {
            armedDel_ = true;
            armedUntil_ = millis() + kArmMs;
            return;
        }
        char m[64];
        snprintf(m, sizeof m, "Equipo \xC2\xAB%s\xC2\xBB borrado", d->name);
        if (Devices::remove(d->id)) conversation::addSystem(m);
        armedDel_ = false;
        detail_ = -1;
        return;
    }
    armedDel_ = false;
    const int dx = x - kPowerCx, dy = y - kPowerCy;
    if (dx * dx + dy * dy <= (kPowerR + 8) * (kPowerR + 8)) {
        alternar(*d);
        return;
    }
    if ((d->caps & CAP_COLOR) && x >= kRightX - 4 && y >= kSwatchY - kSwatchStep / 2 &&
        y < kSwatchY + kSwatchStep * 3 / 2) {
        const int col = (x - kRightX + 4) / kSwatchStep, fila = (y - kSwatchY + kSwatchStep / 2) / kSwatchStep;
        const int idx = fila * kPorFila + col;
        if (col >= 0 && col < kPorFila && idx < kNColores) {
            Devices::setColor(*d, kColores[idx].r, kColores[idx].g, kColores[idx].b);
            if (!d->on) Devices::setPower(*d, true);
            publicar(*d);
        }
        return;
    }
    if (y >= kBtnY && y < kBtnY + kBtnH && x >= kRightX) {
        const bool conSentido = d->caps & CAP_DIRECTION;
        const int16_t mitad = kRightX + kRightW / 2;
        if (conSentido && x < mitad) Devices::setDirection(*d, !d->dir);
        else if (d->type == DT_MOTOR || d->type == DT_CURTAIN) Devices::stop(*d);
        publicar(*d);
    }
}

bool DevicesScreen::canDrag(int16_t, int16_t y) const { return detail_ < 0 && y >= kTop && y < kBottom; }

void DevicesScreen::onDrag(int16_t dy) {
    scroll_ -= dy;
    const int32_t filas = (nTarjetas() + 1) / 2;
    const int32_t total = kGap + strip() + filas * (kTileH + kGap), vista = kBottom - kTop;
    const int32_t maxScroll = total > vista ? total - vista : 0;
    if (scroll_ > maxScroll) scroll_ = maxScroll;
    if (scroll_ < 0) scroll_ = 0;
    pressed_ = -1;
    longFired_ = true;   /* arrastrar no cuenta como mantener */
    dirty_ = true;
}

void DevicesScreen::renderHeader(Frame& f, const char* title, const char* sub, bool back) {
    f.fillRect(0, 0, W, HEADER_H, theme::HEADER);
    int16_t x = 12;
    if (back) {
        draw::backArrow(f, 16, 17, theme::HEADER_TEXT);
        x = 32;
    }
    if (sub) {
        draw::text(f, x, 2, title, theme::HEADER_TEXT, pui::Estilo::MEDIO_N, W - x - 44);
        draw::text(f, x, 20, sub, theme::HEADER_SUB, pui::Estilo::PEQ, W - x - 44);
    } else {
        draw::text(f, x, 8, title, theme::HEADER_TEXT, pui::Estilo::TITULO, W - x - 44);
    }
}

void DevicesScreen::renderTile(Frame& f, const Device& d, int16_t x, int16_t y, bool pressed) {
    const bool on = encendido(d);
    const bool rgb = (d.caps & CAP_COLOR) && d.on;
    draw::card(f, x, y, kTileW, kTileH, 12, pressed ? theme::ROUND_BTN : (on ? theme::TILE_ON : theme::PAGE),
               !pressed);
    /* icono en su circulo: del color de la luz si es RGB */
    const int16_t icx = x + 24, icy = y + 23;
    const uint16_t fondo = rgb ? colorDe(d) : (on ? theme::SEND : theme::ROUND_BTN);
    const uint16_t tinta = rgb && esClaro(d) ? theme::TEXT : (on ? theme::HEADER_TEXT : theme::ICON_OFF);
    draw::circle(f, icx, icy, 15, fondo);
    draw::icon(f, draw::deviceIconId(d.type), icx, icy, tinta, 16);
    if (tieneDetalle(d)) draw::icon(f, pui::Icono::ADELANTE, x + kTileW - 16, y + 17, theme::META, 16);

    draw::text(f, x + 12, y + 41, d.name, theme::TEXT, pui::Estilo::MEDIO_N, kTileW - 22);
    char st[40];
    estadoTexto(d, st, sizeof st);
    draw::text(f, x + 12, y + 58, st, on ? theme::SECTION : theme::META, pui::Estilo::PEQ, kTileW - 22);

    const int v = nivel(d);
    if (on && v >= 0) {   /* barra fina del nivel al pie de la tarjeta */
        const int16_t bx = x + 12, bw = kTileW - 24, by = y + kTileH - 8;
        draw::roundRect(f, bx, by, bw, 3, 1, theme::SWITCH_OFF);
        draw::roundRect(f, bx, by, (int16_t)(bw * v / 100 < 3 ? 3 : bw * v / 100), 3, 1, theme::SEND);
    }
}

void DevicesScreen::renderList(Frame& f) {
    f.fillRect(0, kTop, W, kBottom - kTop, theme::SURFACE);
    if (Devices::count() == 0) {
        const int16_t y0 = (int16_t)(kTop + kGap + strip() + kTileH + 18);
        draw::textCentered(f, W / 2, y0, "Todav\xC3\xAD" "a no hay equipos", theme::TEXT, pui::Estilo::MEDIO_N);
        draw::textCentered(f, W / 2, y0 + 20, "Agrega uno aqu\xC3\xAD o en la web: http://vozagente.local", theme::META,
                           pui::Estilo::PEQ);
    }
    if (puedeAgregar()) {   /* Agregar equipo: tarjeta con borde, al final */
        const int i = Devices::count();
        const int32_t y = tileY(i, scroll_);
        if (y + kTileH > kTop && y < kBottom) {
            pui::Lienzo A = draw::lienzo(f);
            const int16_t x = tileX(i), cx = x + kTileW / 2;
            if (i == pressed_) pui::rectRedondeado(A, x, (int)y, kTileW, kTileH, 12, theme::ROUND_BTN);
            pui::marcoRedondeado(A, x, (int)y, kTileW, kTileH, 12, 1.5f, theme::SWITCH_OFF);
            pui::circulo(A, cx, (int)y + 28, 15, theme::ROUND_HI);
            draw::icon(f, pui::Icono::MAS, cx, (int16_t)(y + 28), theme::SECTION, 16);
            pui::textoCentrado(A, cx, (int)y + 50, "Agregar equipo", theme::SECTION, pui::Estilo::MEDIO_N);
        }
    }
    for (uint8_t i = 0; i < Devices::count(); i++) {
        const int32_t y = tileY(i, scroll_);
        if (y + kTileH + 3 <= kTop || y >= kBottom) continue;
        renderTile(f, *Devices::get(i), tileX(i), (int16_t)y, i == pressed_);
    }
    /* rutinas: pildoras con su nombre (las que quepan) */
    nPills_ = 0;
    if (strip()) {
        pui::Lienzo P = draw::lienzo(f);
        const int32_t sy = kTop + 8 - scroll_;
        int16_t x = kGap;
        for (int k = 0; k < rutinas::count() && nPills_ < kMaxPills; k++) {
            const char* nom = rutinas::get(k).nombre;
            int16_t w = (int16_t)(pui::ancho(nom, pui::Estilo::PEQ_N) + 34);
            if (w > 150) w = 150;
            if (x + w > W - kGap) break;
            if (sy + 30 > kTop && sy < kBottom) {
                pui::rectRedondeado(P, x, (int)sy, w, 30, 15, theme::PAGE);
                pui::marcoRedondeado(P, x, (int)sy, w, 30, 15, 1.2f, theme::ROUND_HI);
                draw::icon(f, pui::Icono::PLAY, x + 15, (int16_t)(sy + 15), theme::SEND, 16);
                pui::texto(P, x + 27, (int)sy + 10, nom, theme::TEXT, pui::Estilo::PEQ_N, w - 34);
            }
            pillX_[nPills_] = x;
            pillW_[nPills_] = w;
            pillRut_[nPills_++] = (int8_t)k;
            x = (int16_t)(x + w + 6);
        }
    }
    int on = 0;
    for (uint8_t i = 0; i < Devices::count(); i++) on += encendido(*Devices::get(i));
    renderHeader(f, "Equipos", nullptr, false);
    char sub[48];
    if (flashUntil_) snprintf(sub, sizeof sub, "%s", flash_);
    else if (avisos::count()) snprintf(sub, sizeof sub, "\xC2\xA1mira Estado!");
    else snprintf(sub, sizeof sub, "%d de %u activos", on, Devices::count());
    pui::Lienzo L = draw::lienzo(f);
    pui::textoDerecha(L, W - 42, 12, sub, avisos::count() ? theme::CHIP : theme::HEADER_SUB, pui::Estilo::PEQ);
}

void DevicesScreen::renderDetail(Frame& f, Device& d) {
    f.fillRect(0, HEADER_H, W, H - HEADER_H - TAB_H, theme::SURFACE);
    char st[40];
    estadoTexto(d, st, sizeof st);
    renderHeader(f, d.name, st, true);
    pui::Lienzo L = draw::lienzo(f);

    /* boton de encendido grande */
    const bool on = encendido(d);
    const uint16_t aro = (d.caps & CAP_COLOR) && d.on ? colorDe(d) : (on ? theme::SEND : theme::SWITCH_OFF);
    pui::circulo(L, kPowerCx, kPowerCy + 2, kPowerR, theme::CARD_SHADOW, 90);
    pui::circulo(L, kPowerCx, kPowerCy, kPowerR, on ? theme::SEND : theme::PAGE);
    pui::anillo(L, kPowerCx, kPowerCy, kPowerR, 3, aro);
    draw::icon(f, pui::Icono::POWER, kPowerCx, kPowerCy, on ? theme::HEADER_TEXT : theme::ICON_OFF, 24);
    const char* etiqueta = d.type == DT_CURTAIN ? (on ? "Abierta" : "Cerrada") : (on ? "Encendido" : "Apagado");
    pui::textoCentrado(L, kPowerCx, kPowerCy + kPowerR + 8, etiqueta, on ? theme::SECTION : theme::META, pui::Estilo::PEQ_N);
    pui::textoCentrado(L, kPowerCx, kPowerCy + kPowerR + 22, "toca para cambiar", theme::META, pui::Estilo::MINI);

    if (const uint8_t cap = capNivel(d)) {
        const int v = slideValue_ >= 0 ? slideValue_ : nivel(d);
        const char* que = cap == CAP_BRIGHTNESS ? "Brillo" : cap == CAP_SPEED ? "Velocidad" : "Posici\xC3\xB3n";
        pui::texto(L, kRightX, kSliderY - 14, que, theme::TEXT, pui::Estilo::PEQ_N);
        char t[8];
        snprintf(t, sizeof t, "%d%%", v);
        pui::textoDerecha(L, kRightX + kRightW, kSliderY - 14, t, theme::SECTION, pui::Estilo::PEQ_N);
        draw::slider(f, kRightX, kSliderY, kRightW, v, sliding_);
    }
    if (d.caps & CAP_COLOR) {
        pui::texto(L, kRightX, kSwatchY - 34, "Color", theme::TEXT, pui::Estilo::PEQ_N);
        for (int i = 0; i < kNColores; i++) {
            const int16_t cx = kRightX + kSwatchR + 2 + (i % kPorFila) * kSwatchStep;
            const int16_t cy = kSwatchY + (i / kPorFila) * kSwatchStep;
            const bool sel = d.r == kColores[i].r && d.g == kColores[i].g && d.b == kColores[i].b;
            if (sel) pui::anillo(L, cx, cy, kSwatchR + 4, 2.5f, theme::SEND);
            pui::circulo(L, cx, cy, kSwatchR, rgb565(kColores[i].r, kColores[i].g, kColores[i].b));
            pui::anillo(L, cx, cy, kSwatchR, 1.0f, theme::SWITCH_OFF);
            if (sel) draw::icon(f, pui::Icono::CHECK, cx, cy, kColores[i].g > 180 ? theme::TEXT : theme::HEADER_TEXT, 16);
        }
    }
    const bool motor = d.type == DT_MOTOR, cortina = d.type == DT_CURTAIN;
    const int16_t mitad = kRightW / 2;
    if (d.caps & CAP_DIRECTION)
        draw::pill(f, kRightX, kBtnY, mitad - 4, kBtnH, d.dir ? "Reversa" : "Adelante", d.dir ? theme::SEND : theme::PAGE,
                   d.dir ? theme::HEADER_TEXT : theme::TEXT, (int)pui::Icono::REFRESCAR);
    if (motor || cortina) {
        const int16_t bx = (d.caps & CAP_DIRECTION) ? (int16_t)(kRightX + mitad + 4) : kRightX;
        const int16_t bw = (d.caps & CAP_DIRECTION) ? (int16_t)(mitad - 4) : kRightW;
        draw::pill(f, bx, kBtnY, bw, kBtnH, "Parar", theme::PAGE, theme::DANGER, (int)pui::Icono::CERRAR);
    }
    /* borrar: el primer toque arma, el segundo borra */
    draw::pill(f, kDelX, kBtnY, kDelW, kBtnH, armedDel_ ? "\xC2\xBFSeguro?" : "Borrar",
               armedDel_ ? theme::DANGER : theme::PAGE, armedDel_ ? theme::HEADER_TEXT : theme::DANGER,
               (int)pui::Icono::PAPELERA);
}

void DevicesScreen::render(Frame& f, uint32_t) {
    if (Device* d = detailDevice()) renderDetail(f, *d);
    else {
        detail_ = -1;
        renderList(f);
    }
    dirty_ = false;
}
