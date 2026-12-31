#include "Draw.h"

#include <string.h>

#include "../../devices.h"
#include "../chat/Utf8Text.h"
#include "../config/PantallaConfig.h"
#include "../display/Theme.h"

namespace draw {

using pui::Estilo;
using pui::Icono;

pui::Lienzo lienzo(Frame& f) { return pui::Lienzo(f.getBuffer(), f.width(), f.height()); }

Estilo estiloDe(uint8_t size) {
    return size >= 3 ? Estilo::ENORME : size == 2 ? Estilo::TITULO : Estilo::PEQ;   /* 2: titulos y botones */
}

namespace {

/* text::toGlyph traduce UTF-8 a CP437 (la fuente clasica); aqui se vuelve al
 * punto Unicode para la letra suavizada. 0xFB es el check del chat. */
uint32_t unicodeDe(uint8_t g) {
    switch (g) {
        case 0xA0: return 0x00E1;   /* a tilde */
        case 0x82: return 0x00E9;
        case 0xA1: return 0x00ED;
        case 0xA2: return 0x00F3;
        case 0xA3: return 0x00FA;
        case 0xA4: return 0x00F1;   /* n virgulilla */
        case 0xA5: return 0x00D1;
        case 0x81: return 0x00FC;
        case 0x9A: return 0x00DC;
        case 0x90: return 0x00C9;
        case 0xA8: return 0x00BF;   /* abre pregunta */
        case 0xAD: return 0x00A1;   /* abre exclamacion */
        case 0xF8: return 0x00B0;   /* grado */
        case 0x87: return 0x00E7;
        case 0xFB: return 0x2713;   /* check */
        case 0xFA: return 0x00B7;   /* punto medio */
        case 0xAE: return 0x00AB;   /* comillas angulares */
        case 0xAF: return 0x00BB;
        default: return g < 0x80 ? g : '?';
    }
}

}  // namespace

int16_t glyphs(Frame& f, int16_t x, int16_t y, const char* g, size_t n, uint16_t color, uint8_t size) {
    pui::Lienzo L = lienzo(f);
    const Estilo e = estiloDe(size);
    int cx = x;
    for (size_t i = 0; i < n; i++) cx += pui::caracter(L, cx, y, unicodeDe((uint8_t)g[i]), color, e);
    return (int16_t)(cx - x);
}

int16_t glyphsWidth(const char* g, size_t n, uint8_t size) {
    const Estilo e = estiloDe(size);
    int w = 0;
    for (size_t i = 0; i < n; i++) w += pui::anchoCp(unicodeDe((uint8_t)g[i]), e);
    return (int16_t)w;
}

int glyphAdvance(uint8_t g) { return pui::anchoCp(unicodeDe(g), Estilo::PEQ); }

int16_t text(Frame& f, int16_t x, int16_t y, const char* utf8, uint16_t color, Estilo e, int16_t maxW) {
    pui::Lienzo L = lienzo(f);
    return (int16_t)(pui::texto(L, x, y, utf8, color, e, maxW) - x);
}

int16_t text(Frame& f, int16_t x, int16_t y, const char* utf8, uint16_t color, uint8_t size, int16_t maxW) {
    return text(f, x, y, utf8, color, estiloDe(size), maxW);
}

int16_t textWidth(const char* utf8, uint8_t size) { return (int16_t)pui::ancho(utf8, estiloDe(size)); }

void textCentered(Frame& f, int16_t cx, int16_t y, const char* utf8, uint16_t color, Estilo e, int16_t maxW) {
    pui::Lienzo L = lienzo(f);
    pui::textoCentrado(L, cx, y, utf8, color, e, maxW);
}

void textCentered(Frame& f, int16_t cx, int16_t y, const char* utf8, uint16_t color, uint8_t size) {
    textCentered(f, cx, y, utf8, color, estiloDe(size));
}

void tiny(Frame& f, int16_t x, int16_t baseline, const char* utf8, uint16_t color) {
    pui::Lienzo L = lienzo(f);
    pui::texto(L, x, baseline - pui::base(Estilo::MINI), utf8, color, Estilo::MINI);
}

int16_t tinyWidth(const char* utf8) { return (int16_t)pui::ancho(utf8, Estilo::MINI); }

void tinyCentered(Frame& f, int16_t cx, int16_t baseline, const char* utf8, uint16_t color) {
    tiny(f, (int16_t)(cx - tinyWidth(utf8) / 2), baseline, utf8, color);
}

/* ── Iconos ─────────────────────────────────────────────────────────── */

void icon(Frame& f, Icono id, int16_t cx, int16_t cy, uint16_t color, int lado) {
    pui::Lienzo L = lienzo(f);
    pui::iconoCentrado(L, id, cx, cy, color, lado);
}

void gear(Frame& f, int16_t cx, int16_t cy, uint16_t color, uint16_t) { icon(f, Icono::AJUSTES, cx, cy, color, 16); }
void sendArrow(Frame& f, int16_t cx, int16_t cy, uint16_t color, uint16_t) { icon(f, Icono::ENVIAR, cx, cy, color, 16); }
void backArrow(Frame& f, int16_t cx, int16_t cy, uint16_t color) { icon(f, Icono::ATRAS, cx, cy, color, 24); }
void chevronDown(Frame& f, int16_t cx, int16_t cy, uint16_t color) { icon(f, Icono::ABAJO, cx, cy, color, 16); }
void backspace(Frame& f, int16_t cx, int16_t cy, uint16_t color, uint16_t) { icon(f, Icono::BORRAR, cx, cy, color, 24); }
void qrIcon(Frame& f, int16_t cx, int16_t cy, uint16_t color) { icon(f, Icono::QR, cx, cy, color, 16); }
void mic(Frame& f, int16_t cx, int16_t cy, uint16_t color, uint16_t) { icon(f, Icono::MIC, cx, cy, color, 16); }

void shiftArrow(Frame& f, int16_t cx, int16_t cy, uint16_t color, bool filled, bool locked) {
    icon(f, locked ? Icono::MAYUS_FIJA : Icono::MAYUS, cx, cy, color, 16);
    if (filled && !locked) {   /* una vez: relleno */
        pui::Lienzo L = lienzo(f);
        pui::icono(L, Icono::MAYUS_FIJA, cx - 8, cy - 8, color, 16, 160);
    }
}

void doubleTick(Frame& f, int16_t x, int16_t baseline, uint16_t color) {
    pui::Lienzo L = lienzo(f);
    for (int k = 0; k < 2; k++) {
        const float ox = x + k * 4.0f;
        pui::linea(L, ox, baseline - 2.5f, ox + 2, baseline - 0.5f, color, 1.2f);
        pui::linea(L, ox + 2, baseline - 0.5f, ox + 6, baseline - 5.5f, color, 1.2f);
    }
}

void tabIcon(Frame& f, int i, int16_t cx, int16_t cy, uint16_t color, uint16_t) {
    static const Icono kTab[4] = {Icono::CHAT, Icono::EQUIPOS, Icono::ESTADO, Icono::AJUSTES};
    icon(f, kTab[i >= 0 && i < 4 ? i : 3], cx, cy, color, 16);
}

void header(Frame& f, const Cabecera& c) {
    constexpr int16_t W = SCREEN_W;
    f.fillRect(0, 0, W, HEADER_H, theme::HEADER);
    const int16_t x = c.atras ? 32 : 12;
    if (c.atras) backArrow(f, 16, 17, theme::HEADER_TEXT);
    int16_t reserva = 44;
    if (c.derecha) {
        pui::Lienzo L = lienzo(f);
        reserva = (int16_t)(pui::ancho(c.derecha, pui::Estilo::PEQ) + 22);
        pui::textoDerecha(L, W - 12, 12, c.derecha, theme::HEADER_SUB, pui::Estilo::PEQ);
    }
    if (c.conIcono) {
        reserva = 52;
        icon(f, c.icono, W - 22, 17, theme::HEADER_TEXT, c.ladoIcono);
    }
    const int16_t maxW = (int16_t)(W - x - reserva);
    if (c.sub) {
        text(f, x, 2, c.titulo, theme::HEADER_TEXT, pui::Estilo::MEDIO_N, maxW);
        text(f, x, 20, c.sub, theme::HEADER_SUB, pui::Estilo::PEQ, maxW);
    } else {
        text(f, x, 8, c.titulo, theme::HEADER_TEXT, pui::Estilo::TITULO, maxW);
    }
}

void Toast::mostrar(const char* msg, uint32_t now, uint32_t ms) {
    strlcpy(msg_, msg, sizeof msg_);
    hasta_ = (now + ms) | 1;   /* nunca 0: 0 es "sin aviso" */
}

bool Toast::vencio(uint32_t now) {
    if (!hasta_ || (int32_t)(now - hasta_) < 0) return false;
    hasta_ = 0;
    return true;
}

void Toast::render(Frame& f, int16_t yAbajo) const {
    if (!hasta_) return;
    constexpr int16_t W = SCREEN_W;
    pui::Lienzo L = lienzo(f);
    const int w = pui::ancho(msg_, pui::Estilo::PEQ_N) + 28;
    const int tw = w > W - 16 ? W - 16 : w;
    pui::rectRedondeado(L, (W - tw) / 2, yAbajo - 40, tw, 30, 15, theme::TEXT, 235);
    pui::textoCentrado(L, W / 2, yAbajo - 30, msg_, theme::PAGE, pui::Estilo::PEQ_N, tw - 20);
}

Icono deviceIconId(uint8_t type) {
    switch ((DevType)type) {
        case DT_LED: return Icono::LED;
        case DT_BULB: return Icono::BOMBILLA;
        case DT_RGB: return Icono::RGB;
        case DT_STRIP: return Icono::TIRA;
        case DT_MOTOR: return Icono::VENTILADOR;
        case DT_CURTAIN: return Icono::PERSIANA;
        default: return Icono::ENCHUFE;
    }
}

void deviceIcon(Frame& f, uint8_t type, int16_t cx, int16_t cy, uint16_t color, uint16_t bg) {
    circle(f, cx, cy, 13, bg);
    icon(f, deviceIconId(type), cx, cy, color, 16);
}

/* ── Controles ──────────────────────────────────────────────────────── */

void roundRect(Frame& f, int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, uint16_t color) {
    pui::Lienzo L = lienzo(f);
    pui::rectRedondeado(L, x, y, w, h, r, color);
}

void circle(Frame& f, int16_t cx, int16_t cy, int16_t r, uint16_t color) {
    pui::Lienzo L = lienzo(f);
    pui::circulo(L, cx, cy, r, color);
}

void card(Frame& f, int16_t x, int16_t y, int16_t w, int16_t h, int16_t r, uint16_t color, bool shadow) {
    pui::Lienzo L = lienzo(f);
    if (shadow) {   /* sombra difusa: dos capas desplazadas hacia abajo */
        pui::rectRedondeado(L, x, y + 2, w, h, r, theme::CARD_SHADOW, 70);
        pui::rectRedondeado(L, x, y + 1, w, h, r, theme::CARD_SHADOW, 110);
    }
    pui::rectRedondeado(L, x, y, w, h, r, color);
}

void toggle(Frame& f, int16_t x, int16_t y, bool on) {
    pui::Lienzo L = lienzo(f);
    pui::rectRedondeado(L, x, y + 2, 34, 14, 7, on ? theme::SEND : theme::SWITCH_OFF);
    const float kx = on ? x + 25.0f : x + 9.0f;
    pui::circulo(L, kx, y + 10.0f, 7.5f, theme::CARD_SHADOW, 90);   /* sombra del pomo */
    pui::circulo(L, kx, y + 9.0f, 7.0f, theme::KNOB);
}

void roundButton(Frame& f, int16_t cx, int16_t cy, char sign, bool pressed) {
    pui::Lienzo L = lienzo(f);
    pui::circulo(L, cx, cy, 11, pressed ? theme::ROUND_HI : theme::ROUND_BTN);
    pui::linea(L, cx - 4.5f, cy, cx + 4.5f, cy, theme::VALUE, 2.0f);
    if (sign == '+') pui::linea(L, cx, cy - 4.5f, cx, cy + 4.5f, theme::VALUE, 2.0f);
}

void slider(Frame& f, int16_t x, int16_t y, int16_t w, int pct, bool active) {
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    pui::Lienzo L = lienzo(f);
    const int16_t fill = (int16_t)((w - 16) * pct / 100);
    pui::rectRedondeado(L, x, y + 7, w, 6, 3, theme::SWITCH_OFF);
    pui::rectRedondeado(L, x, y + 7, fill + 8, 6, 3, theme::SEND);
    const float kx = x + 8.0f + fill;
    if (active) pui::circulo(L, kx, y + 10.0f, 13.0f, theme::SEND, 50);   /* halo al arrastrar */
    pui::circulo(L, kx, y + 11.0f, 8.5f, theme::CARD_SHADOW, 90);
    pui::circulo(L, kx, y + 10.0f, 8.0f, theme::KNOB);
    pui::anillo(L, kx, y + 10.0f, 8.0f, 2.0f, theme::SEND);
}

void pill(Frame& f, int16_t x, int16_t y, int16_t w, int16_t h, const char* label, uint16_t bg, uint16_t fg,
          int iconId) {
    roundRect(f, x, y, w, h, h / 2, bg);
    const int tw = pui::ancho(label, Estilo::PEQ_N) + (iconId >= 0 ? 20 : 0);
    int tx = x + (w - tw) / 2;
    if (iconId >= 0) {
        icon(f, (Icono)iconId, (int16_t)(tx + 8), (int16_t)(y + h / 2), fg, 16);
        tx += 20;
    }
    text(f, (int16_t)tx, (int16_t)(y + (h - 10) / 2), label, fg, Estilo::PEQ_N);
}

void signalBars(Frame& f, int16_t x, int16_t y, int pct, uint16_t on, uint16_t off) {
    const int llenas = pct >= 75 ? 4 : pct >= 50 ? 3 : pct >= 25 ? 2 : pct > 0 ? 1 : 0;
    pui::Lienzo L = lienzo(f);
    for (int i = 0; i < 4; i++) {
        const int h = 3 + i * 3;
        pui::rectRedondeado(L, x + i * 4, y + 12 - h, 3, h, 1, i < llenas ? on : off);
    }
}

/* ── Teclado ───────────────────────────────────────────────────────── */

void keyboard(Frame& f, kb::Layout& k, int pressed, bool sendEnabled) {
    const int16_t top = k.origin();
    f.fillRect(0, top, f.width(), kb::kHeight, theme::KB_BG);
    char label[8];
    pui::Lienzo L = lienzo(f);
    for (int i = 0; i < k.count(); i++) {
        const kb::Key& key = k.key(i);
        const bool special = key.action == kb::Action::SHIFT || key.action == kb::Action::BACKSPACE ||
                             key.action == kb::Action::LAYER || key.action == kb::Action::HIDE ||
                             key.action == kb::Action::MORE;
        uint16_t bg = special ? theme::KEY_SPECIAL : theme::KEY;
        if (key.action == kb::Action::SEND) bg = sendEnabled ? theme::SEND : theme::SWITCH_OFF;
        if (i == pressed) bg = theme::KEY_PRESSED;
        pui::rectRedondeado(L, key.x, key.y + 1, key.w, key.h, 5, theme::KEY_SHADOW);
        pui::rectRedondeado(L, key.x, key.y, key.w, key.h, 5, bg);
        const int16_t cx = key.x + key.w / 2, cy = key.y + key.h / 2;
        switch (key.action) {
            case kb::Action::CHAR:
                k.labelFor(i, label, sizeof label);
                pui::textoCentrado(L, cx, cy - 9, label, theme::KEY_TEXT, Estilo::GRANDE);
                break;
            case kb::Action::SHIFT:
                shiftArrow(f, cx, cy, theme::KEY_TEXT, k.shift() != kb::Shift::OFF, k.shift() == kb::Shift::LOCK);
                break;
            case kb::Action::BACKSPACE: icon(f, Icono::BORRAR, cx, cy, theme::KEY_TEXT, 16); break;
            case kb::Action::LAYER:
            case kb::Action::MORE: pui::textoCentrado(L, cx, cy - 5, key.label, theme::KEY_TEXT, Estilo::PEQ_N); break;
            case kb::Action::SPACE: pui::textoCentrado(L, cx, cy - 5, "espacio", theme::META, Estilo::PEQ); break;
            case kb::Action::HIDE: icon(f, Icono::ABAJO, cx, cy, theme::KEY_TEXT, 16); break;
            case kb::Action::SEND: icon(f, Icono::ENVIAR, cx + 1, cy, theme::HEADER_TEXT, 16); break;
            default: break;
        }
    }
    /* globo con la letra ampliada sobre la tecla pulsada (el dedo la tapa) */
    if (pressed >= 0 && pressed < k.count() && k.key(pressed).action == kb::Action::CHAR) {
        const kb::Key& key = k.key(pressed);
        int16_t px = key.x + key.w / 2 - 19;
        if (px < 2) px = 2;
        if (px > f.width() - 40) px = (int16_t)(f.width() - 40);
        const int16_t py = key.y - 46;
        pui::rectRedondeado(L, px, py + 2, 38, 44, 8, theme::CARD_SHADOW, 120);
        pui::rectRedondeado(L, px, py, 38, 44, 8, theme::KEY);
        k.labelFor(pressed, label, sizeof label);
        pui::textoCentrado(L, px + 19, py + 9, label, theme::KEY_TEXT, Estilo::ENORME);
    }
}

}  // namespace draw
