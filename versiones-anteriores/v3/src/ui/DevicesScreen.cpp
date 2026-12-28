#include <Arduino.h>
#include <stdio.h>

#include "../../devices.h"
#include "../../net.h"
#include "../app/Avisos.h"
#include "../display/Theme.h"
#include "Draw.h"
#include "Screens.h"

/*
 * EQUIPOS: lo mismo que la pestana "Dispositivos" de la web.
 *
 *   Lista:   (icono) Nombre                [interruptor]
 *                    Encendido · 40%
 *   Detalle: interruptor grande, deslizador (brillo / velocidad / posicion),
 *            colores (RGB y tiras), Invertir y Parar (motores y cortinas).
 *
 * Los cambios van por Devices::set*, igual que POST /api/devices/{id}/state:
 * se aplican al GPIO, se guardan solos (devices.json) y se publican por MQTT.
 * Crear o mover dispositivos (elegir pines) sigue haciendose en la web.
 */

namespace {

constexpr int16_t W = SCREEN_W, H = SCREEN_H;
constexpr int16_t kRowH = 44;
constexpr int16_t kListTop = HEADER_H;
constexpr int16_t kListBottom = H - TAB_H;

struct Swatch {
    const char* nombre;
    uint8_t r, g, b;
};
/* los mismos valores que colors.h */
const Swatch kColores[] = {{"rojo", 255, 0, 0},       {"naranja", 255, 90, 0},     {"amarillo", 255, 200, 0},
                           {"verde", 0, 255, 0},      {"cian", 0, 255, 255},       {"azul", 0, 0, 255},
                           {"morado", 128, 0, 255},   {"rosa", 255, 105, 180},     {"magenta", 255, 0, 255},
                           {"blanco calido", 255, 190, 120}, {"blanco frio", 200, 220, 255}, {"blanco", 255, 255, 255}};
constexpr int kNColores = sizeof kColores / sizeof kColores[0];

/* detalle: zonas */
constexpr int16_t kToggleY = HEADER_H + 8;
constexpr int16_t kSliderY = HEADER_H + 44;
constexpr int16_t kSliderX = 16, kSliderW = W - 32;
constexpr int16_t kColorY = HEADER_H + 84;
constexpr int16_t kBtnY = HEADER_H + 136;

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

void estadoTexto(const Device& d, char* out, size_t n) {
    if (d.type == DT_CURTAIN) {
        if (d.position == 0) snprintf(out, n, "Cerrada");
        else snprintf(out, n, "Abierta %u%%", d.position);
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

void boton(Frame& f, int16_t x, int16_t y, int16_t w, const char* txt, bool on) {
    f.fillRoundRect(x, y, w, 28, 14, on ? theme::SEND : theme::ROUND_BTN);
    draw::textCentered(f, x + w / 2, y + 10, txt, on ? theme::HEADER_TEXT : theme::TEXT);
}

}  // namespace

void DevicesScreen::enter(uint32_t) {
    detail_ = -1;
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
    return dirty_;
}

Device* DevicesScreen::detailDevice() const {
    if (detail_ < 0) return nullptr;
    for (uint8_t i = 0; i < Devices::count(); i++)
        if (Devices::get(i)->id == detail_) return Devices::get(i);
    return nullptr;
}

int DevicesScreen::rowAt(int16_t y) const {
    if (y < kListTop || y >= kListBottom) return -1;
    const int i = (y - kListTop + scroll_) / kRowH;
    return i < Devices::count() ? i : -1;
}

void DevicesScreen::onDown(int16_t x, int16_t y, uint32_t) {
    Device* d = detailDevice();
    sliding_ = d && capNivel(*d) && y >= kSliderY - 6 && y < kSliderY + 26;
    if (sliding_) onMove(x, y, 0);
    pressed_ = d ? -1 : rowAt(y);
    dirty_ = true;
}

void DevicesScreen::onMove(int16_t x, int16_t, uint32_t) {
    if (!sliding_) return;
    int v = (x - kSliderX - 8) * 100 / (kSliderW - 16);
    v = v < 0 ? 0 : (v > 100 ? 100 : v);
    if (v != slideValue_) {
        slideValue_ = v;
        dirty_ = true;
    }
}

void DevicesScreen::onRelease() {
    Device* d = detailDevice();
    if (sliding_ && d && slideValue_ >= 0) {
        switch (capNivel(*d)) {
            case CAP_BRIGHTNESS: Devices::setBrightness(*d, slideValue_); break;
            case CAP_SPEED: Devices::setSpeed(*d, slideValue_); break;
            case CAP_POSITION: Devices::setPosition(*d, slideValue_); break;
        }
        publicar(*d);
    }
    sliding_ = false;
    slideValue_ = -1;
    pressed_ = -1;
    dirty_ = true;
}

void DevicesScreen::onTap(int16_t x, int16_t y, uint32_t) {
    dirty_ = true;
    Device* d = detailDevice();
    if (!d) {
        if (y < HEADER_H) return;
        const int i = rowAt(y);
        if (i < 0) return;
        Device& dv = *Devices::get(i);
        if (x >= W - 60) alternar(dv);   /* el interruptor */
        else detail_ = dv.id;
        return;
    }
    if (y < HEADER_H) {   /* flecha atras */
        if (x < 120) detail_ = -1;
        return;
    }
    if (y >= kToggleY && y < kToggleY + 30) {
        alternar(*d);
        return;
    }
    if ((d->caps & CAP_COLOR) && y >= kColorY && y < kColorY + 44) {
        const int col = (x - 10) / 25, fila = (y - kColorY) / 22;
        const int idx = fila * 12 + col;
        if (col >= 0 && col < 12 && idx < kNColores) {
            Devices::setColor(*d, kColores[idx].r, kColores[idx].g, kColores[idx].b);
            if (!d->on) Devices::setPower(*d, true);
            publicar(*d);
        }
        return;
    }
    if (y >= kBtnY && y < kBtnY + 28) {
        if ((d->caps & CAP_DIRECTION) && x < W / 2) Devices::setDirection(*d, !d->dir);
        else if (d->type == DT_MOTOR || d->type == DT_CURTAIN) Devices::stop(*d);
        publicar(*d);
    }
}

bool DevicesScreen::canDrag(int16_t, int16_t y) const { return detail_ < 0 && y >= kListTop && y < kListBottom; }

void DevicesScreen::onDrag(int16_t dy) {
    scroll_ -= dy;
    const int32_t total = Devices::count() * kRowH, vista = kListBottom - kListTop;
    const int32_t maxScroll = total > vista ? total - vista : 0;
    if (scroll_ > maxScroll) scroll_ = maxScroll;
    if (scroll_ < 0) scroll_ = 0;
    pressed_ = -1;
    dirty_ = true;
}

void DevicesScreen::renderHeader(Frame& f, const char* title, const char* sub, bool back) {
    f.fillRect(0, 0, W, HEADER_H, theme::HEADER);
    int16_t x = 12;
    if (back) {
        draw::backArrow(f, 16, 17, theme::HEADER_TEXT);
        x = 34;
    }
    draw::text(f, x, sub ? 3 : 10, title, theme::HEADER_TEXT, 2, W - x - 40);   /* a la derecha, el QR */
    if (sub) draw::text(f, x, 22, sub, theme::HEADER_SUB, 1, W - x - 40);
}

void DevicesScreen::renderList(Frame& f) {
    f.fillRect(0, kListTop, W, kListBottom - kListTop, theme::PAGE);
    char st[40];
    if (Devices::count() == 0) {
        draw::textCentered(f, W / 2, 90, "No hay dispositivos", theme::TEXT, 2);
        draw::textCentered(f, W / 2, 118, "Cr\xC3\xA9" "alos en la web: http://vozagente.local", theme::META);
    }
    for (uint8_t i = 0; i < Devices::count(); i++) {
        const int32_t y = kListTop + i * kRowH - scroll_;
        if (y + kRowH <= kListTop || y >= kListBottom) continue;
        const Device& d = *Devices::get(i);
        const int16_t yy = (int16_t)y;
        if (i == pressed_) f.fillRect(0, yy, W, kRowH, theme::DIVIDER);
        const bool on = encendido(d);
        const uint16_t ic = (d.caps & CAP_COLOR) && d.on ? rgb565(d.r, d.g, d.b) : (on ? theme::SEND : theme::META);
        draw::deviceIcon(f, d.type, 26, yy + kRowH / 2, ic, on ? theme::ROUND_HI : theme::ROUND_BTN);
        draw::text(f, 48, yy + 10, d.name, theme::TEXT, 1, W - 120);
        estadoTexto(d, st, sizeof st);
        draw::text(f, 48, yy + 24, st, on ? theme::SEND : theme::META, 1, W - 120);
        draw::toggle(f, W - 50, yy + 13, on);
        f.drawFastHLine(48, yy + kRowH - 1, W - 60, theme::DIVIDER);
    }
    int on = 0;
    for (uint8_t i = 0; i < Devices::count(); i++) on += encendido(*Devices::get(i));
    char sub[48];
    if (avisos::count()) snprintf(sub, sizeof sub, "%d activos de %u \xC2\xB7 \xC2\xA1mira Estado!", on, Devices::count());
    else snprintf(sub, sizeof sub, "%d activos de %u", on, Devices::count());
    renderHeader(f, "Equipos", sub, false);
}

void DevicesScreen::renderDetail(Frame& f, Device& d) {
    f.fillRect(0, HEADER_H, W, H - HEADER_H - TAB_H, theme::PAGE);
    char st[40];
    estadoTexto(d, st, sizeof st);
    renderHeader(f, d.name, st, true);

    const bool on = encendido(d);
    draw::text(f, 16, kToggleY + 11, d.type == DT_CURTAIN ? (on ? "Abierta" : "Cerrada") : (on ? "Encendido" : "Apagado"),
               theme::TEXT, 1);
    draw::toggle(f, W - 52, kToggleY + 6, on);

    if (const uint8_t cap = capNivel(d)) {
        const int v = slideValue_ >= 0 ? slideValue_ : nivel(d);
        const char* que = cap == CAP_BRIGHTNESS ? "Brillo" : cap == CAP_SPEED ? "Velocidad" : "Posici\xC3\xB3n";
        char t[24];
        snprintf(t, sizeof t, "%s %d%%", que, v);
        draw::text(f, 16, kSliderY - 10, t, theme::META);
        draw::slider(f, kSliderX, kSliderY, kSliderW, v, sliding_);
    }
    if (d.caps & CAP_COLOR) {
        for (int i = 0; i < kNColores; i++) {
            const int16_t cx = 10 + (i % 12) * 25 + 12, cy = kColorY + (i / 12) * 22 + 11;
            const bool sel = d.r == kColores[i].r && d.g == kColores[i].g && d.b == kColores[i].b;
            if (sel) f.fillCircle(cx, cy, 11, theme::SEND);
            f.fillCircle(cx, cy, 9, rgb565(kColores[i].r, kColores[i].g, kColores[i].b));
            f.drawCircle(cx, cy, 9, theme::SWITCH_OFF);
        }
    }
    const bool motor = d.type == DT_MOTOR, cortina = d.type == DT_CURTAIN;
    if (d.caps & CAP_DIRECTION) boton(f, 16, kBtnY, W / 2 - 24, d.dir ? "Reversa" : "Adelante", d.dir);
    if (motor || cortina) boton(f, W / 2 + 8, kBtnY, W / 2 - 24, "Parar", false);
}

void DevicesScreen::render(Frame& f, uint32_t) {
    if (Device* d = detailDevice()) renderDetail(f, *d);
    else {
        detail_ = -1;
        renderList(f);
    }
    dirty_ = false;
}
