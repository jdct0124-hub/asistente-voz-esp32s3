#include <Arduino.h>
#include <stdio.h>
#include <time.h>

#include "../../devices.h"
#include "../../net.h"
#include "../../voice.h"
#include "../app/Clock.h"
#include "../display/Theme.h"
#include "Draw.h"
#include "Screens.h"

/*
 * RELOJ EN REPOSO (v3.4): lo que se ve tras un rato sin tocar la pantalla
 * (Ajustes > Reloj en reposo).
 *
 *   ┌──────────────────────────────────────┐
 *   │                                      │   fondo oscuro siempre (tambien en
 *   │             15:42                    │   el tema claro), con un halo del
 *   │           ━━━━━━─────                │   color principal; los dos puntos
 *   │      martes, 30 de diciembre         │   parpadean; la barra son los
 *   │                                      │   segundos del minuto
 *   │  (wifi MiCasa) (luz 2 encendidos)    │
 *   │        (mic Di "Jarvis")             │
 *   └──────────────────────────────────────┘
 *
 * Un toque vuelve a la pantalla de antes (ese toque no hace nada mas). La voz
 * o una orden nueva despiertan directamente en el chat (lo decide Ui).
 */

namespace {

constexpr int16_t W = SCREEN_W, H = SCREEN_H;
constexpr uint16_t kTinta = rgb565(0xEE, 0xF2, 0xF4);
constexpr uint16_t kSuave = rgb565(0x9A, 0xA8, 0xB2);
constexpr uint16_t kPista = rgb565(0x2A, 0x36, 0x3E);
constexpr uint16_t kPildora = rgb565(0x18, 0x22, 0x29);
constexpr uint16_t kArriba = rgb565(0x10, 0x18, 0x20), kAbajo = rgb565(0x02, 0x04, 0x07);

const char* const kDias[7] = {"domingo", "lunes", "martes", "mi\xC3\xA9rcoles", "jueves", "viernes", "s\xC3\xA1" "bado"};
const char* const kMeses[12] = {"enero", "febrero", "marzo", "abril", "mayo", "junio",
                                "julio", "agosto", "septiembre", "octubre", "noviembre", "diciembre"};

int encendidos() {
    int n = 0;
    for (uint8_t i = 0; i < Devices::count(); i++) {
        const Device& d = *Devices::get(i);
        n += d.type == DT_CURTAIN ? d.position > 0 : d.on;
    }
    return n;
}

struct Pildora {
    pui::Icono  icono;
    char        texto[40];
    uint16_t    color;
    int16_t     w;
};

int16_t medir(Pildora& p) {
    p.w = (int16_t)(pui::ancho(p.texto, pui::Estilo::PEQ_N) + 40);
    return p.w;
}

void pinta(Frame& f, const Pildora& p, int16_t x, int16_t y) {
    pui::Lienzo L = draw::lienzo(f);
    pui::rectRedondeado(L, x, y, p.w, 28, 14, kPildora);
    draw::icon(f, p.icono, x + 16, y + 14, p.color, 16);
    pui::texto(L, x + 29, y + 9, p.texto, kTinta, pui::Estilo::PEQ_N);
}

/* una fila de pildoras centrada */
void fila(Frame& f, Pildora* p, int n, int16_t y) {
    int16_t total = (int16_t)(8 * (n - 1));
    for (int i = 0; i < n; i++) total = (int16_t)(total + p[i].w);
    int16_t x = (int16_t)((W - total) / 2);
    for (int i = 0; i < n; i++) {
        pinta(f, p[i], x, y);
        x = (int16_t)(x + p[i].w + 8);
    }
}

}  // namespace

void ClockScreen::enter(uint32_t) { dirty_ = true; }

bool ClockScreen::needsRender(uint32_t now) {
    const uint32_t s = now / 500;   /* medio segundo: los dos puntos parpadean */
    if (s != tick_) {
        tick_ = s;
        dirty_ = true;
    }
    return dirty_;
}

void ClockScreen::onTap(int16_t, int16_t, uint32_t) { ui::wake(); }

void ClockScreen::render(Frame& f, uint32_t now) {
    /* fondo: degradado vertical y un halo del color principal detras de la hora */
    for (int16_t y = 0; y < H; y++) {
        const int t = 255 - y * 255 / (H - 1);
        f.drawFastHLine(0, y, W, pui::mezcla(kArriba, kAbajo, t));
    }
    pui::Lienzo L = draw::lienzo(f);
    const uint16_t acento = theme::muestraAcento(theme::acento());
    pui::circulo(L, W / 2, 86, 118, acento, 14);
    pui::circulo(L, W / 2, 86, 80, acento, 12);

    /* la hora */
    struct tm t;
    const bool ntp = appClock::localTime(t);
    int hh, mm, ss;
    if (ntp) {
        hh = t.tm_hour;
        mm = t.tm_min;
        ss = t.tm_sec;
    } else {   /* reloj manual (/hora HH:MM): sin segundos de verdad */
        const uint16_t m = appClock::minuteOfDay();
        hh = m / 60;
        mm = m % 60;
        ss = (int)((millis() / 1000) % 60);
    }
    char h2[4], m2[4];
    snprintf(h2, sizeof h2, "%02d", hh);
    snprintf(m2, sizeof m2, "%02d", mm);
    const int wh = pui::ancho(h2, pui::Estilo::RELOJ), wc = pui::ancho(":", pui::Estilo::RELOJ),
              wm = pui::ancho(m2, pui::Estilo::RELOJ);
    int x = (W - (wh + wc + wm)) / 2;
    const int y = 30;
    x = pui::texto(L, x, y, h2, kTinta, pui::Estilo::RELOJ);
    const bool puntos = (now / 500) % 2 == 0;
    x = pui::texto(L, x, y - 4, ":", puntos ? kTinta : pui::mezcla(kTinta, kArriba, 60), pui::Estilo::RELOJ);
    pui::texto(L, x, y, m2, kTinta, pui::Estilo::RELOJ);

    /* los segundos: una barra fina con su punto */
    const int bw = 150, bx = (W - bw) / 2, by = 116;
    pui::rectRedondeado(L, bx, by, bw, 4, 2, kPista);
    const int lleno = bw * (ss + 1) / 60;
    pui::rectRedondeado(L, bx, by, lleno < 4 ? 4 : lleno, 4, 2, acento);
    pui::circulo(L, bx + (lleno < 4 ? 4 : lleno) - 2, by + 1.5f, 3.5f, kTinta);

    /* la fecha */
    char fecha[48];
    if (ntp) snprintf(fecha, sizeof fecha, "%s, %d de %s", kDias[t.tm_wday % 7], t.tm_mday, kMeses[t.tm_mon % 12]);
    else snprintf(fecha, sizeof fecha, "Hora sin sincronizar");
    pui::textoCentrado(L, W / 2, 130, fecha, kSuave, pui::Estilo::MEDIO);

    /* el estado, en pildoras */
    Pildora p[3];
    int n = 0;
    if (Net::connected()) {
        p[n] = Pildora{pui::Icono::WIFI, {}, acento, 0};
        snprintf(p[n].texto, sizeof p[n].texto, "%s", Net::ssid().c_str());
    } else {
        p[n] = Pildora{pui::Icono::WIFI_OFF, {}, theme::DANGER, 0};
        snprintf(p[n].texto, sizeof p[n].texto, "Sin WiFi");
    }
    medir(p[n++]);
    const int on = encendidos();
    p[n] = Pildora{pui::Icono::BOMBILLA, {}, on ? rgb565(0xFF, 0xC8, 0x3C) : kSuave, 0};
    if (Devices::count() == 0) snprintf(p[n].texto, sizeof p[n].texto, "Sin equipos");
    else if (on == 0) snprintf(p[n].texto, sizeof p[n].texto, "Todo apagado");
    else if (on == 1) snprintf(p[n].texto, sizeof p[n].texto, "1 encendido");
    else snprintf(p[n].texto, sizeof p[n].texto, "%d encendidos", on);
    medir(p[n++]);
    if (Voice::state() != VS_OFF) {
        p[n] = Pildora{pui::Icono::MIC, {}, acento, 0};
        snprintf(p[n].texto, sizeof p[n].texto, "Di \xC2\xAB%s\xC2\xBB", Voice::offlineReady() ? "Jarvis" : "tu orden");
        medir(p[n++]);
    }
    if (n == 3 && p[0].w + p[1].w + p[2].w + 16 > W - 16) {   /* no caben en una fila: dos */
        fila(f, p, 2, 160);
        fila(f, p + 2, 1, 194);
    } else {
        fila(f, p, n, 172);
    }
    pui::textoCentrado(L, W / 2, 228, "Toca la pantalla para volver", rgb565(0x5A, 0x66, 0x6E), pui::Estilo::MINI);
    dirty_ = false;
}
