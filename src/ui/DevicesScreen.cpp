#include <Arduino.h>
#include <stdio.h>

#include "../../devices.h"
#include "../app/Avisos.h"
#include "../chat/Conversation.h"
#include "../rutinas/Rutinas.h"
#include "../display/Theme.h"
#include "Draw.h"
#include "EquipoVista.h"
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
 *   El detalle de un equipo es su propia pantalla: DeviceScreen (v5).
 *
 * Encima de las tarjetas, si hay rutinas, una fila de pildoras: un toque
 * ejecuta la rutina (v3.4).
 *
 * Tras las tarjetas, "Agregar equipo" abre Nuevo equipo (v3.5).
 *
 * Los cambios van por Devices::set*, igual que POST /api/devices/{id}/state:
 * se aplican al GPIO, se guardan solos (devices.json, con retardo) y Devices
 * avisa a MQTT. Cambiar los pines de uno ya creado sigue en la web.
 */

namespace {

constexpr int16_t W = SCREEN_W, H = SCREEN_H;
constexpr int16_t kTop = HEADER_H, kBottom = H - TAB_H;
constexpr int16_t kGap = 8;
constexpr int16_t kTileW = (W - 3 * kGap) / 2;   /* 148 */
constexpr int16_t kTileH = 78;
constexpr int16_t kDetailZone = 40;              /* esquina de arriba a la derecha: abre el detalle */
constexpr uint32_t kLongPressMs = 550, kFlashMs = 2500;
constexpr int16_t kStripH = 40;   /* fila de rutinas */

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
    pressed_ = -1;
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
        const uint32_t h = vista::huella();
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
    return dirty_;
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
    longFired_ = false;
    pressed_ = rowAt(x, y);
    dirty_ = true;
}

void DevicesScreen::onHold(uint32_t now) {
    /* mantener pulsada una tarjeta abre su detalle */
    if (pressed_ < 0 || pressed_ >= Devices::count() || longFired_ || now - downAt_ < kLongPressMs) return;
    longFired_ = true;
    const uint8_t id = Devices::get(pressed_)->id;
    pressed_ = -1;
    DeviceScreen::abrir(id);
}

void DevicesScreen::onRelease() {
    pressed_ = -1;
    dirty_ = true;
}

void DevicesScreen::onTap(int16_t x, int16_t y, uint32_t) {
    dirty_ = true;
    if (longFired_) return;   /* ya abrio el detalle al mantener */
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
    if (esquina && vista::tieneDetalle(dv)) DeviceScreen::abrir(dv.id);
    else vista::alternar(dv);
}

bool DevicesScreen::canDrag(int16_t, int16_t y) const { return y >= kTop && y < kBottom; }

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
    draw::Cabecera c{title};
    c.sub = sub;
    c.atras = back;
    draw::header(f, c);
}

void DevicesScreen::renderTile(Frame& f, const Device& d, int16_t x, int16_t y, bool pressed) {
    const bool on = vista::encendido(d);
    const bool rgb = (d.caps & CAP_COLOR) && d.on;
    draw::card(f, x, y, kTileW, kTileH, 12, pressed ? theme::ROUND_BTN : (on ? theme::TILE_ON : theme::PAGE),
               !pressed);
    /* icono en su circulo: del color de la luz si es RGB */
    const int16_t icx = x + 24, icy = y + 23;
    const uint16_t fondo = rgb ? vista::colorDe(d) : (on ? theme::SEND : theme::ROUND_BTN);
    const uint16_t tinta = rgb && vista::esClaro(d) ? theme::TEXT : (on ? theme::HEADER_TEXT : theme::ICON_OFF);
    draw::circle(f, icx, icy, 15, fondo);
    draw::icon(f, draw::deviceIconId(d.type), icx, icy, tinta, 16);
    if (vista::tieneDetalle(d)) draw::icon(f, pui::Icono::ADELANTE, x + kTileW - 16, y + 17, theme::META, 16);

    draw::text(f, x + 12, y + 41, d.name, theme::TEXT, pui::Estilo::MEDIO_N, kTileW - 22);
    char st[40];
    vista::estadoTexto(d, st, sizeof st);
    draw::text(f, x + 12, y + 58, st, on ? theme::SECTION : theme::META, pui::Estilo::PEQ, kTileW - 22);

    const int v = vista::nivel(d);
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
    for (uint8_t i = 0; i < Devices::count(); i++) on += vista::encendido(*Devices::get(i));
    renderHeader(f, "Equipos", nullptr, false);
    char sub[48];
    if (flashUntil_) snprintf(sub, sizeof sub, "%s", flash_);
    else if (avisos::count()) snprintf(sub, sizeof sub, "\xC2\xA1mira Estado!");
    else snprintf(sub, sizeof sub, "%d de %u activos", on, Devices::count());
    pui::Lienzo L = draw::lienzo(f);
    pui::textoDerecha(L, W - 42, 12, sub, avisos::count() ? theme::CHIP : theme::HEADER_SUB, pui::Estilo::PEQ);
}

void DevicesScreen::render(Frame& f, uint32_t) {
    renderList(f);
    dirty_ = false;
}
