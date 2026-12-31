#include <Arduino.h>
#include <WiFi.h>
#include <stdio.h>
#include <string.h>

#include "../../api.h"
#include "../../config.h"
#include "../../net.h"
#include "../../settings.h"
#include "../display/Theme.h"
#include "Draw.h"
#include "Screens.h"

/*
 * QR DE LA WEB (se abre con el icono de QR de la cabecera):
 *
 *   ┌──────────────────────────────────────┐
 *   │ <-  Abre la web                      │
 *   │ ┌───────────┐  Escanéalo con la      │
 *   │ │ ▓▓ ▓ ▓ ▓▓ │  cámara del móvil      │
 *   │ │ ▓ ▓▓ ▓ ▓▓ │  Debe estar conectado a│
 *   │ │ ▓▓ ▓▓  ▓▓ │  MiCasa                │
 *   │ └───────────┘  http://192.168.0.104  │
 *   └──────────────────────────────────────┘
 *
 * El QR lleva http://<IP>: con la WiFi de casa, la IP de la placa; en modo
 * portal, la del punto de acceso (y la red es "Asistente-Voz"). Se rehace si
 * cambia la IP o la red. Tocar en cualquier sitio vuelve a la pestana anterior.
 */

namespace {

constexpr int16_t W = SCREEN_W, H = SCREEN_H;
constexpr int16_t kBoxX = 8, kBoxY = HEADER_H + 4, kBoxMax = H - kBoxY - 4;   /* 198 px */
constexpr int     kQuiet = 2;                    /* margen blanco, en modulos */
constexpr uint32_t kCheckMs = 1000;

/* Varias lineas de hasta `cols` x 6 px (letra proporcional desde v3.3): corta
 * por palabras (si una no cabe, la parte) y nunca dentro de un caracter UTF-8.
 * Devuelve la y siguiente. */
int16_t wrapped(Frame& f, int16_t x, int16_t y, const char* s, uint16_t color, int cols, int maxLines) {
    for (int line = 0; *s && line < maxLines; line++) {
        size_t n = strlen(s), cut = (size_t)pui::cabe(s, cols * 6, pui::Estilo::PEQ);
        if (cut == 0 && n) { const char* q = s; pui::siguiente(q); cut = (size_t)(q - s); }
        if (cut < n && s[cut] != ' ') {
            size_t sp = cut;
            while (sp > 0 && s[sp] != ' ') sp--;
            if (sp > 0) cut = sp;
        }
        char buf[72];
        if (cut >= sizeof buf) cut = sizeof buf - 1;
        memcpy(buf, s, cut);
        buf[cut] = '\0';
        draw::text(f, x, y, buf, color);
        s += cut;
        while (*s == ' ') s++;
        y += 11;
    }
    return y;
}

}  // namespace

void QrScreen::refresh() {
    const bool portal = Net::mode() == NET_PORTAL;
    char ssid[sizeof ssid_], url[sizeof url_];
    strlcpy(ssid, portal ? AP_SSID : (Net::connected() ? WiFi.SSID().c_str() : ""), sizeof ssid);
    const String ip = Net::ip();
    if (ip.length()) snprintf(url, sizeof url, "http://%s", ip.c_str());
    else url[0] = '\0';
    if (!strcmp(ssid, ssid_) && !strcmp(url, url_)) return;
    strlcpy(ssid_, ssid, sizeof ssid_);
    strlcpy(url_, url, sizeof url_);
    if (!url_[0] || !qr::encode(url_, code_)) code_ = qr::Code{};
    dirty_ = true;
}

void QrScreen::enter(uint32_t now) {
    ssid_[0] = url_[0] = '\0';
    code_ = qr::Code{};
    checkAt_ = now;
    dirty_ = true;
    refresh();
}

bool QrScreen::needsRender(uint32_t now) {
    if (now - checkAt_ >= kCheckMs) {   /* la red puede caerse o cambiar de IP */
        checkAt_ = now;
        refresh();
    }
    return dirty_;
}

void QrScreen::onTap(int16_t, int16_t, uint32_t) { ui::back(); }

void QrScreen::render(Frame& f, uint32_t) {
    f.fillRect(0, HEADER_H, W, H - HEADER_H, theme::PAGE);
    f.fillRect(0, 0, W, HEADER_H, theme::HEADER);
    draw::backArrow(f, 16, 17, theme::HEADER_TEXT);
    draw::text(f, 34, 3, "Abre la web", theme::HEADER_TEXT, 2);
    draw::text(f, 34, 22, "en el m\xC3\xB3vil o en el PC", theme::HEADER_SUB);

    if (!code_.side) {
        draw::textCentered(f, W / 2, 100, "Sin WiFi", theme::DANGER, 2);
        draw::textCentered(f, W / 2, 128, "Reconectando... vuelve a intentarlo en un momento", theme::META);
        dirty_ = false;
        return;
    }

    /* el QR: modulos cuadrados del mayor tamano entero que quepa */
    const int mods = code_.side + 2 * kQuiet;
    const int16_t scale = (int16_t)(kBoxMax / mods), box = (int16_t)(mods * scale);
    const int16_t bx = kBoxX, by = (int16_t)(kBoxY + (kBoxMax - box) / 2);
    f.fillRect(bx, by, box, box, theme::QR_LIGHT);
    for (int y = 0; y < code_.side; y++)
        for (int x = 0; x < code_.side; x++)
            if (code_.at(x, y))
                f.fillRect((int16_t)(bx + (x + kQuiet) * scale), (int16_t)(by + (y + kQuiet) * scale), scale, scale,
                           theme::QR_DARK);
    f.drawRect(bx - 1, by - 1, box + 2, box + 2, theme::DIVIDER);

    /* a la derecha, que hacer */
    const int16_t tx = (int16_t)(bx + box + 10), colW = (int16_t)(W - tx - 6);
    const int cols = colW / 6;
    int16_t y = HEADER_H + 14;
    y = wrapped(f, tx, y, "Escan\xC3\xA9" "alo con la c\xC3\xA1mara del m\xC3\xB3vil.", theme::META, cols, 3) + 10;
    y = wrapped(f, tx, y, "Debe estar conectado", theme::TEXT, cols, 1);
    y = wrapped(f, tx, y, "a la red WiFi:", theme::TEXT, cols, 1) + 3;
    if (draw::textWidth(ssid_, 2) <= colW) {
        draw::text(f, tx, y, ssid_, theme::SECTION, 2);
        y += 22;
    } else {
        y = wrapped(f, tx, y, ssid_, theme::SECTION, cols, 3) + 6;
    }
    if (Net::mode() == NET_PORTAL) {   /* v5: el portal tiene clave (A7) */
        char clave[40];
        snprintf(clave, sizeof clave, "Clave: %s", cfg.apPass.c_str());
        y = wrapped(f, tx, y, clave, theme::VALUE, cols, 1) + 2;
    }
    y = wrapped(f, tx, y + 4, "O escribe:", theme::META, cols, 1) + 1;
    y = wrapped(f, tx, y, url_ + 7, theme::VALUE, cols, 2);   /* sin "http://" */
    char pin[24];   /* v5: la web pide este PIN la primera vez (C1) */
    snprintf(pin, sizeof pin, "PIN: %s", Api::pin());
    draw::text(f, tx, (int16_t)(H - 32), pin, theme::SECTION, 2);
    draw::text(f, tx, (int16_t)(H - 14), "Toca para volver", theme::META);
    dirty_ = false;
}
