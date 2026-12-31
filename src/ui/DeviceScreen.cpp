#include <Arduino.h>
#include <stdio.h>

#include "../../devices.h"
#include "../chat/Conversation.h"
#include "../display/Theme.h"
#include "Draw.h"
#include "EquipoVista.h"
#include "Screens.h"

/*
 * EQUIPO (v5; antes el "modo detalle" de DevicesScreen): un equipo abierto.
 *
 *   ┌──────────────────────────────────────┐
 *   │ <- Lampara           Encendido · 40% │
 *   │   ( ⏻ )     Brillo              40%  │
 *   │ Encendido   ▬▬▬▬▬▬▬▬○──────────────  │  deslizador: se aplica en vivo
 *   │             Color  ● ● ● ● ● ●       │
 *   │                    ● ● ● ● ● ●       │
 *   │ [Borrar]    [Adelante]  [Parar]      │  Borrar pide un segundo toque
 *   └──────────────────────────────────────┘
 *
 * Antes vivia dentro de la lista con detail_ = -1 y cada manejador empezaba
 * con "si hay detalle...": dos pantallas en una. Ahora cada una es la suya.
 */

namespace {

constexpr int16_t W = SCREEN_W, H = SCREEN_H;
constexpr int16_t kTop = HEADER_H, kBottom = H - TAB_H;
constexpr uint32_t kLiveMs = 120, kArmMs = 3000;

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

uint8_t s_abrir = 0;   /* el que pidio abrir() */

}  // namespace

void DeviceScreen::abrir(uint8_t id) {
    s_abrir = id;
    ui::go(ScreenId::EQUIPO);
}

void DeviceScreen::enter(uint32_t) {
    id_ = s_abrir;
    armed_ = false;
    sliding_ = false;
    slideValue_ = -1;
    dirty_ = true;
}

Device* DeviceScreen::dispositivo() const { return Devices::byId(id_); }

bool DeviceScreen::needsRender(uint32_t now) {
    if (now - lastPoll_ >= 500) {   /* tambien cambia por voz o por la web */
        lastPoll_ = now;
        const uint32_t h = vista::huella();
        if (h != hash_) {
            hash_ = h;
            dirty_ = true;
        }
    }
    if (armed_ && now >= armedUntil_) {
        armed_ = false;
        dirty_ = true;
    }
    return dirty_;
}

void DeviceScreen::onDown(int16_t x, int16_t y, uint32_t now) {
    Device* d = dispositivo();
    sliding_ = d && vista::capNivel(*d) && x >= kRightX - 8 && y >= kSliderY - 4 && y < kSliderY + 28;
    if (sliding_) onMove(x, y, now);
    dirty_ = true;
}

void DeviceScreen::onMove(int16_t x, int16_t, uint32_t now) {
    if (!sliding_) return;
    int v = (x - kRightX - 8) * 100 / (kRightW - 16);
    v = v < 0 ? 0 : (v > 100 ? 100 : v);
    if (v != slideValue_) {
        slideValue_ = v;
        dirty_ = true;
    }
    /* en vivo: se ve la luz cambiar mientras se arrastra (el guardado ya va con retardo) */
    Device* d = dispositivo();
    if (d && now - lastLive_ >= kLiveMs) {
        lastLive_ = now;
        vista::aplicarNivel(*d, slideValue_);
    }
}

void DeviceScreen::onRelease() {
    Device* d = dispositivo();
    if (sliding_ && d && slideValue_ >= 0) vista::aplicarNivel(*d, slideValue_);
    sliding_ = false;
    slideValue_ = -1;
    dirty_ = true;
}

void DeviceScreen::onTap(int16_t x, int16_t y, uint32_t) {
    dirty_ = true;
    Device* d = dispositivo();
    if (!d || (y < HEADER_H && x < 120)) {   /* flecha atras (o el equipo ya no existe) */
        ui::go(ScreenId::DEVICES);
        return;
    }
    if (y >= kBtnY && y < kBtnY + kBtnH && x >= kDelX && x < kDelX + kDelW) {   /* Borrar */
        if (!armed_) {
            armed_ = true;
            armedUntil_ = millis() + kArmMs;
            return;
        }
        char m[64];
        snprintf(m, sizeof m, "Equipo \xC2\xAB%s\xC2\xBB borrado", d->name);
        if (Devices::remove(d->id)) {
            conversation::addSystem(m);
            DevicesScreen::anunciar(m);
        }
        ui::go(ScreenId::DEVICES);
        return;
    }
    armed_ = false;
    const int dx = x - kPowerCx, dy = y - kPowerCy;
    if (dx * dx + dy * dy <= (kPowerR + 8) * (kPowerR + 8)) {
        vista::alternar(*d);
        return;
    }
    if ((d->caps & CAP_COLOR) && x >= kRightX - 4 && y >= kSwatchY - kSwatchStep / 2 &&
        y < kSwatchY + kSwatchStep * 3 / 2) {
        const int col = (x - kRightX + 4) / kSwatchStep, fila = (y - kSwatchY + kSwatchStep / 2) / kSwatchStep;
        const int idx = fila * kPorFila + col;
        if (col >= 0 && col < kPorFila && idx < kNColores) {
            Devices::setColor(*d, kColores[idx].r, kColores[idx].g, kColores[idx].b);
            if (!d->on) Devices::setPower(*d, true);
        }
        return;
    }
    if (y >= kBtnY && y < kBtnY + kBtnH && x >= kRightX) {
        const bool conSentido = d->caps & CAP_DIRECTION;
        const int16_t mitad = kRightX + kRightW / 2;
        if (conSentido && x < mitad) Devices::setDirection(*d, !d->dir);
        else if (d->type == DT_MOTOR || d->type == DT_CURTAIN) Devices::stop(*d);
    }
}

void DeviceScreen::renderDetalle(Frame& f, Device& d) {
    f.fillRect(0, HEADER_H, W, H - HEADER_H - TAB_H, theme::SURFACE);
    char st[40];
    vista::estadoTexto(d, st, sizeof st);
    draw::Cabecera c{d.name};
    c.sub = st;
    draw::header(f, c);
    pui::Lienzo L = draw::lienzo(f);

    /* boton de encendido grande */
    const bool on = vista::encendido(d);
    const uint16_t aro = (d.caps & CAP_COLOR) && d.on ? vista::colorDe(d) : (on ? theme::SEND : theme::SWITCH_OFF);
    pui::circulo(L, kPowerCx, kPowerCy + 2, kPowerR, theme::CARD_SHADOW, 90);
    pui::circulo(L, kPowerCx, kPowerCy, kPowerR, on ? theme::SEND : theme::PAGE);
    pui::anillo(L, kPowerCx, kPowerCy, kPowerR, 3, aro);
    draw::icon(f, pui::Icono::POWER, kPowerCx, kPowerCy, on ? theme::HEADER_TEXT : theme::ICON_OFF, 24);
    const char* etiqueta = d.type == DT_CURTAIN ? (on ? "Abierta" : "Cerrada") : (on ? "Encendido" : "Apagado");
    pui::textoCentrado(L, kPowerCx, kPowerCy + kPowerR + 8, etiqueta, on ? theme::SECTION : theme::META, pui::Estilo::PEQ_N);
    pui::textoCentrado(L, kPowerCx, kPowerCy + kPowerR + 22, "toca para cambiar", theme::META, pui::Estilo::MINI);

    if (const uint8_t cap = vista::capNivel(d)) {
        const int v = slideValue_ >= 0 ? slideValue_ : vista::nivel(d);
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
    draw::pill(f, kDelX, kBtnY, kDelW, kBtnH, armed_ ? "\xC2\xBFSeguro?" : "Borrar",
               armed_ ? theme::DANGER : theme::PAGE, armed_ ? theme::HEADER_TEXT : theme::DANGER,
               (int)pui::Icono::PAPELERA);
}

void DeviceScreen::render(Frame& f, uint32_t) {
    if (Device* d = dispositivo()) {
        renderDetalle(f, *d);
    } else {   /* lo borraron desde la web o por voz mientras estaba abierto */
        f.fillRect(0, HEADER_H, W, H - HEADER_H - TAB_H, theme::SURFACE);
        draw::Cabecera c{"Equipo"};
        draw::header(f, c);
        draw::textCentered(f, W / 2, 110, "Este equipo ya no existe", theme::TEXT, pui::Estilo::MEDIO_N);
        draw::textCentered(f, W / 2, 132, "Toca para volver a la lista", theme::META, pui::Estilo::PEQ);
    }
    dirty_ = false;
}
