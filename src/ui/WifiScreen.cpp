#include <Arduino.h>
#include <ArduinoJson.h>
#include <math.h>
#include <string.h>

#include "../../config.h"

#include "../../net.h"
#include "../../settings.h"
#include "../chat/Utf8Text.h"
#include "../display/Theme.h"
#include "Draw.h"
#include "Screens.h"

/*
 * RED WIFI (v3.3): elegir la red y escribir la contrasena en la pantalla.
 *
 *   LISTA      estado actual + redes encontradas (senal, candado). Tocar una
 *              red pide su contrasena; "Otra red..." pide tambien el nombre.
 *   ESCRIBIR   campo con la contrasena oculta (el ojo la muestra) y el
 *              teclado, con la capa #+= para los simbolos.
 *   PROBANDO   Net::requestConnect() prueba la red SIN guardarla: solo si
 *              conecta se guarda; si falla, la red anterior sigue intacta.
 *
 * Nada de esto bloquea: el escaneo es asincrono y la conexion va por pasos
 * en Net::loop(). La contrasena guardada nunca se muestra y la escrita se
 * borra de la RAM al enviarla.
 */

namespace {

constexpr int16_t W = SCREEN_W, H = SCREEN_H;
constexpr int16_t kListTop = HEADER_H + 44;   /* debajo de la tarjeta de estado */
constexpr int16_t kRowH = 34;
constexpr int16_t kFieldY = HEADER_H + 10, kFieldH = 34;
constexpr uint32_t kBlinkMs = 500, kPeekMs = 900;

/* lo que tiene que caber: SSID 32 bytes, clave WPA2 63 */
constexpr size_t kMaxSsid = 32, kMaxPass = 63;

const char kBullet[] = "\xE2\x80\xA2";   /* • */

}  // namespace

void WifiScreen::enter(uint32_t now) {
    phase_ = Phase::LIST;
    scroll_ = 0;
    pressed_ = -1;
    count_ = 0;
    startScan(now);
    dirty_ = true;
}

void WifiScreen::leave() { wipe(); }

void WifiScreen::wipe() {
    memset(pass_, 0, sizeof pass_);
    passLen_ = 0;
}

void WifiScreen::startScan(uint32_t now) {
    Net::startScan();
    scanning_ = true;
    scanTries_ = 0;
    scanAt_ = now;
}

void WifiScreen::pollScan(uint32_t now) {
    if (!scanning_) return;
    JsonDocument doc;
    JsonArray a = doc.to<JsonArray>();
    if (!Net::scanToJson(a)) return;
    /* si el escaneo no llego a arrancar (habia una conexion en marcha), otra vez */
    if (a.size() == 0 && scanTries_ < 3 && now - scanAt_ < 20000) {
        scanTries_++;
        Net::startScan();
        return;
    }
    scanning_ = false;
    count_ = 0;
    for (JsonObject o : a) {
        if (count_ >= kMaxNets) break;
        Net_& n = nets_[count_++];
        strlcpy(n.ssid, o["ssid"] | "", sizeof n.ssid);
        n.pct = (uint8_t)(int)(o["pct"] | 0);
        n.secure = strcmp(o["sec"] | "abierta", "abierta") != 0;
        n.current = o["actual"] | false;
    }
    /* la actual primero, luego por senal */
    for (int i = 1; i < count_; i++)
        for (int j = i; j > 0; j--) {
            const Net_& p = nets_[j - 1];
            const Net_& q = nets_[j];
            if ((q.current && !p.current) || (q.current == p.current && q.pct > p.pct)) {
                const Net_ t = nets_[j - 1];
                nets_[j - 1] = nets_[j];
                nets_[j] = t;
            } else break;
        }
    dirty_ = true;
}

void WifiScreen::update(uint32_t now) {
    pollScan(now);
    if (phase_ == Phase::TESTING) {
        const WifiTest t = Net::testState();
        if (t != lastTest_) {
            lastTest_ = t;
            dirty_ = true;
        }
    }
}

bool WifiScreen::needsRender(uint32_t now) {
    const uint32_t ph = (phase_ == Phase::TYPING ? now / kBlinkMs : 0) +
                        (phase_ == Phase::TESTING || scanning_ ? now / 120 : 0) * 7 +
                        (peekUntil_ && now < peekUntil_ ? 1 : 0);
    if (ph != tick_) {
        tick_ = ph;
        dirty_ = true;
    }
    if (peekUntil_ && now >= peekUntil_) {
        peekUntil_ = 0;
        dirty_ = true;
    }
    return dirty_;
}

/* ── tactil ───────────────────────────────────────────────────────────── */

int WifiScreen::rowAt(int16_t y) const {
    if (y < kListTop || y >= H - TAB_H) return -1;
    const int i = (y - kListTop + scroll_) / kRowH;
    return i <= count_ ? i : -1;   /* count_ = la fila "Otra red..." */
}

void WifiScreen::beginTyping(bool askName, const char* ssid) {
    askName_ = askName;
    strlcpy(ssid_, ssid, sizeof ssid_);
    wipe();
    nameLen_ = 0;
    name_[0] = '\0';
    show_ = false;
    peekUntil_ = 0;
    kb_.setLayer(kb::Layer::LETTERS);
    kb_.setShift(kb::Shift::OFF);
    pressed_ = -1;
    phase_ = Phase::TYPING;
}

void WifiScreen::onDown(int16_t x, int16_t y, uint32_t now) {
    if (phase_ == Phase::TYPING && y >= kb_.origin()) {
        pressed_ = kb_.hit(x, y);
        if (pressed_ >= 0 && kb_.key(pressed_).action == kb::Action::BACKSPACE) {
            erase();
            repeatAt_ = now + 450;
        }
    } else if (phase_ == Phase::LIST) {
        pressed_ = rowAt(y);
    }
    dirty_ = true;
}

void WifiScreen::onMove(int16_t x, int16_t y, uint32_t) {
    if (phase_ != Phase::TYPING || pressed_ < 0 || kb_.key(pressed_).action == kb::Action::BACKSPACE) return;
    const int k = kb_.hit(x, y);
    if (k >= 0 && k != pressed_ && kb_.key(k).action != kb::Action::BACKSPACE) {
        pressed_ = k;
        dirty_ = true;
    }
}

void WifiScreen::onHold(uint32_t now) {
    if (phase_ != Phase::TYPING || pressed_ < 0 || kb_.key(pressed_).action != kb::Action::BACKSPACE) return;
    if ((int32_t)(now - repeatAt_) < 0) return;
    erase();
    repeatAt_ = now + 80;
}

char* WifiScreen::field(size_t*& len, size_t& cap) {
    const bool nombre = askName_ && !nameDone_;
    len = nombre ? &nameLen_ : &passLen_;
    cap = nombre ? kMaxSsid : kMaxPass;
    return nombre ? name_ : pass_;
}

void WifiScreen::erase() {
    size_t* len;
    size_t cap;
    char* s = field(len, cap);
    *len = text::popCodepoint(s, *len);
    dirty_ = true;
}

void WifiScreen::type(const char* utf8, uint32_t now) {
    size_t* len;
    size_t cap;
    char* s = field(len, cap);
    const size_t n = strlen(utf8);
    if (n == 0 || *len + n > cap) return;
    memcpy(s + *len, utf8, n + 1);
    *len += n;
    if (s == pass_) peekUntil_ = now + kPeekMs;   /* se ve la ultima letra un momento */
    dirty_ = true;
}

void WifiScreen::submit(uint32_t now) {
    if (askName_ && !nameDone_) {   /* primero el nombre, luego la clave */
        if (nameLen_ == 0) return;
        strlcpy(ssid_, name_, sizeof ssid_);
        nameDone_ = true;
        kb_.setLayer(kb::Layer::LETTERS);
        dirty_ = true;
        return;
    }
    Net::requestConnect(String(ssid_), String(pass_));
    wipe();
    lastTest_ = WT_PENDING;
    testAt_ = now;
    phase_ = Phase::TESTING;
    dirty_ = true;
}

void WifiScreen::onTap(int16_t x, int16_t y, uint32_t now) {
    dirty_ = true;
    if (y < HEADER_H) {
        if (x < 120) {   /* atras */
            if (phase_ == Phase::LIST) ui::go(ScreenId::SETTINGS);
            else { phase_ = Phase::LIST; wipe(); }
        } else if (phase_ == Phase::LIST && x >= W - 44) {
            startScan(now);
        }
        return;
    }
    switch (phase_) {
        case Phase::LIST: {
            const int i = rowAt(y);
            if (i < 0 || i != pressed_) return;
            nameDone_ = false;
            if (i == count_) { beginTyping(true, ""); return; }   /* Otra red... */
            const Net_& n = nets_[i];
            if (!n.secure) {   /* abierta: sin clave */
                strlcpy(ssid_, n.ssid, sizeof ssid_);
                askName_ = false;
                wipe();
                submit(now);
                return;
            }
            beginTyping(false, n.ssid);
            return;
        }
        case Phase::TYPING: {
            if (y >= kb_.origin()) {
                if (pressed_ < 0 || kb_.key(pressed_).action == kb::Action::BACKSPACE) return;
                char out[8];
                switch (kb_.press(pressed_, out, sizeof out, now)) {
                    case kb::Action::CHAR:
                    case kb::Action::SPACE: type(out, now); break;
                    case kb::Action::SEND: submit(now); break;
                    case kb::Action::HIDE: phase_ = Phase::LIST; wipe(); break;
                    default: break;
                }
                return;
            }
            /* el ojo, a la derecha del campo */
            if (y >= kFieldY && y < kFieldY + kFieldH && x >= W - 52) show_ = !show_;
            return;
        }
        case Phase::TESTING: {
            const WifiTest t = Net::testState();
            if (t == WT_OK && y >= H - TAB_H - 46) ui::go(ScreenId::SETTINGS);
            if (t == WT_FAIL && y >= H - TAB_H - 46) {
                if (x < W / 2) beginTyping(false, ssid_);   /* reintentar la clave */
                else phase_ = Phase::LIST;
            }
            return;
        }
    }
}

void WifiScreen::onRelease() {
    pressed_ = -1;
    dirty_ = true;
}

bool WifiScreen::canDrag(int16_t, int16_t y) const { return phase_ == Phase::LIST && y >= kListTop && y < H - TAB_H; }

void WifiScreen::onDrag(int16_t dy) {
    scroll_ -= dy;
    const int32_t total = (count_ + 1) * kRowH, vista = H - TAB_H - kListTop;
    const int32_t maxScroll = total > vista ? total - vista : 0;
    if (scroll_ > maxScroll) scroll_ = maxScroll;
    if (scroll_ < 0) scroll_ = 0;
    pressed_ = -1;
    dirty_ = true;
}

/* ── dibujo ───────────────────────────────────────────────────────────── */

void WifiScreen::renderHeader(Frame& f, const char* title, const char* sub, bool refresh) {
    f.fillRect(0, 0, W, HEADER_H, theme::HEADER);
    draw::backArrow(f, 16, 17, theme::HEADER_TEXT);
    if (sub) {
        draw::text(f, 32, 2, title, theme::HEADER_TEXT, pui::Estilo::MEDIO_N, W - 84);
        draw::text(f, 32, 20, sub, theme::HEADER_SUB, pui::Estilo::PEQ, W - 84);
    } else {
        draw::text(f, 32, 8, title, theme::HEADER_TEXT, pui::Estilo::TITULO, W - 84);
    }
    if (refresh) draw::icon(f, pui::Icono::REFRESCAR, W - 22, 17, theme::HEADER_TEXT, 16);
}

void WifiScreen::spinner(Frame& f, int16_t cx, int16_t cy, int16_t r, uint32_t now, uint16_t color) {
    pui::Lienzo L = draw::lienzo(f);
    pui::anillo(L, cx, cy, r, 3, theme::SWITCH_OFF);
    const float a0 = (now % 1200) / 1200.0f * 6.2832f;
    for (int k = 0; k < 10; k++) {   /* un arco de 110 grados que gira */
        const float a = a0 + k * 0.19f;
        pui::circulo(L, cx + (r - 1.5f) * cosf(a), cy + (r - 1.5f) * sinf(a), 1.8f, color);
    }
}

void WifiScreen::renderList(Frame& f, uint32_t now) {
    const int16_t bottom = H - TAB_H;
    f.fillRect(0, HEADER_H, W, bottom - HEADER_H, theme::PAGE);

    for (int i = 0; i <= count_ && !(scanning_ && count_ == 0); i++) {   /* buscando: solo el indicador */
        const int32_t y = kListTop + i * kRowH - scroll_;
        if (y + kRowH <= kListTop || y >= bottom) continue;
        const int16_t yy = (int16_t)y;
        if (i == pressed_) f.fillRect(0, yy, W, kRowH, theme::DIVIDER);
        if (i == count_) {
            draw::icon(f, pui::Icono::WIFI, 24, yy + kRowH / 2, theme::META, 16);
            draw::text(f, 44, yy + 10, "Otra red (oculta)\xE2\x80\xA6", theme::META, pui::Estilo::MEDIO);
            continue;
        }
        const Net_& n = nets_[i];
        draw::signalBars(f, 16, yy + 11, n.pct, n.current ? theme::SEND : theme::VALUE, theme::SWITCH_OFF);
        draw::text(f, 44, yy + (n.current ? 4 : 10), n.ssid, theme::TEXT, n.current ? pui::Estilo::MEDIO_N : pui::Estilo::MEDIO,
                   W - 110);
        if (n.current) draw::text(f, 44, yy + 20, "Conectada", theme::SECTION, pui::Estilo::PEQ);
        if (n.secure) draw::icon(f, pui::Icono::CANDADO, W - 44, yy + kRowH / 2, theme::META, 16);
        draw::icon(f, pui::Icono::ADELANTE, W - 18, yy + kRowH / 2, theme::SWITCH_OFF, 16);
        f.drawFastHLine(44, yy + kRowH - 1, W - 56, theme::DIVIDER);
    }

    /* tarjeta de estado arriba (tapa lo que suba al desplazar) */
    f.fillRect(0, HEADER_H, W, kListTop - HEADER_H, theme::SURFACE);
    const bool ok = Net::connected();
    draw::card(f, 8, HEADER_H + 5, W - 16, 34, 10, theme::PAGE);
    draw::icon(f, ok ? pui::Icono::WIFI : pui::Icono::WIFI_OFF, 26, HEADER_H + 22, ok ? theme::SEND : theme::DANGER, 16);
    char linea[96];
    if (ok) snprintf(linea, sizeof linea, "%s \xC2\xB7 %s \xC2\xB7 %d%%", Net::ssid().c_str(), Net::ip().c_str(), Net::signalPct());
    else if (Net::mode() == NET_PORTAL) snprintf(linea, sizeof linea, "Sin red: portal \"%s\" abierto", AP_SSID);
    else snprintf(linea, sizeof linea, "Sin conexi\xC3\xB3n");
    draw::text(f, 42, HEADER_H + 9, ok ? "Conectado" : "Desconectado", ok ? theme::SECTION : theme::DANGER, pui::Estilo::PEQ_N);
    draw::text(f, 42, HEADER_H + 22, linea, theme::META, pui::Estilo::PEQ, W - 60);

    if (scanning_ && count_ == 0) {
        spinner(f, W / 2, kListTop + 40, 12, now, theme::SEND);
        draw::textCentered(f, W / 2, kListTop + 60, "Buscando redes\xE2\x80\xA6", theme::META, pui::Estilo::PEQ);
    }
    char sub[40];
    if (scanning_) snprintf(sub, sizeof sub, "buscando redes\xE2\x80\xA6");
    else snprintf(sub, sizeof sub, "%d redes \xC2\xB7 solo 2,4 GHz", count_);
    renderHeader(f, "Red WiFi", sub, true);
}

void WifiScreen::renderTyping(Frame& f, uint32_t now) {
    const bool nombre = askName_ && !nameDone_;
    f.fillRect(0, HEADER_H, W, kb_.origin() - HEADER_H, theme::SURFACE);
    char titulo[64];
    if (nombre) snprintf(titulo, sizeof titulo, "Nombre de la red");
    else snprintf(titulo, sizeof titulo, "Contrase\xC3\xB1" "a de %s", ssid_);
    renderHeader(f, titulo, nullptr, false);

    draw::card(f, 8, kFieldY, W - 16, kFieldH, 10, theme::PAGE);
    pui::Lienzo L = draw::lienzo(f);
    const int16_t tx = 20, ty = kFieldY + 10;
    /* lo que se ve: el nombre tal cual; la clave con puntos (o en claro con el ojo) */
    char vista[kMaxPass * 3 + 4];
    if (nombre || show_) {
        strlcpy(vista, nombre ? name_ : pass_, sizeof vista);
    } else {
        vista[0] = '\0';
        size_t pos = 0;
        const char* p = pass_;
        int quedan = 0;
        for (const char* q = pass_; *q;) { pui::siguiente(q); quedan++; }
        while (*p) {
            const char* ini = p;
            pui::siguiente(p);
            quedan--;
            const bool ultima = quedan == 0 && peekUntil_ && now < peekUntil_;
            if (ultima) {   /* la ultima letra, un momento */
                const size_t n = (size_t)(p - ini);
                memcpy(vista + pos, ini, n);
                pos += n;
            } else {
                memcpy(vista + pos, kBullet, 3);
                pos += 3;
            }
        }
        vista[pos] = '\0';
    }
    const int maxW = W - 96;
    const char* desde = vista;   /* si no cabe, se ve el final */
    while (*desde && pui::ancho(desde, pui::Estilo::MEDIO) > maxW) pui::siguiente(desde);
    const size_t len = nombre ? nameLen_ : passLen_;
    int fin = tx;
    if (len == 0) pui::texto(L, tx, ty, nombre ? "Escribe el nombre exacto" : "Escribe la contrase\xC3\xB1" "a",
                             theme::PLACEHOLDER, pui::Estilo::MEDIO);
    else fin = pui::texto(L, tx, ty, desde, theme::TEXT, pui::Estilo::MEDIO);
    if ((now / kBlinkMs) % 2 == 0) f.fillRect(fin + 1, ty - 1, 2, 15, theme::CURSOR);
    if (!nombre) draw::icon(f, show_ ? pui::Icono::OJO_NO : pui::Icono::OJO, W - 32, kFieldY + kFieldH / 2, theme::META, 24);

    char ayuda[64];
    if (nombre) snprintf(ayuda, sizeof ayuda, "May\xC3\xBAsculas y min\xC3\xBAsculas cuentan. Luego, la clave.");
    else snprintf(ayuda, sizeof ayuda, "%u caracteres \xC2\xB7 #+= para s\xC3\xAD" "mbolos \xC2\xB7 \xE2\x96\xB8 conectar",
                  (unsigned)passLen_);
    pui::texto(L, 14, kFieldY + kFieldH + 8, ayuda, theme::META, pui::Estilo::PEQ, W - 28);

    draw::keyboard(f, kb_, pressed_, nombre ? nameLen_ > 0 : true);
}

void WifiScreen::renderTesting(Frame& f, uint32_t now) {
    const int16_t bottom = H - TAB_H;
    f.fillRect(0, HEADER_H, W, bottom - HEADER_H, theme::SURFACE);
    renderHeader(f, "Red WiFi", ssid_, false);
    const WifiTest t = Net::testState();
    const int16_t cx = W / 2, cy = HEADER_H + 50;
    pui::Lienzo L = draw::lienzo(f);
    const String msg = Net::testMessage();
    if (t == WT_OK) {
        pui::circulo(L, cx, cy, 24, theme::SEND);
        draw::icon(f, pui::Icono::CHECK, cx, cy, theme::HEADER_TEXT, 24);
        pui::textoCentrado(L, cx, cy + 34, "Conectado", theme::SECTION, pui::Estilo::TITULO);
        pui::textoCentrado(L, cx, cy + 58, msg.c_str(), theme::META, pui::Estilo::PEQ, W - 24);
        draw::pill(f, 60, bottom - 42, W - 120, 32, "Listo", theme::SEND, theme::HEADER_TEXT);
    } else if (t == WT_FAIL) {
        pui::circulo(L, cx, cy, 24, theme::DANGER);
        draw::icon(f, pui::Icono::CERRAR, cx, cy, theme::HEADER_TEXT, 24);
        pui::textoCentrado(L, cx, cy + 34, "No se pudo conectar", theme::DANGER, pui::Estilo::TITULO);
        pui::textoCentrado(L, cx, cy + 58, msg.c_str(), theme::TEXT, pui::Estilo::PEQ, W - 24);
        pui::textoCentrado(L, cx, cy + 74, "Tu red anterior sigue guardada.", theme::META, pui::Estilo::PEQ);
        draw::pill(f, 12, bottom - 42, W / 2 - 18, 32, "Reintentar", theme::SEND, theme::HEADER_TEXT,
                   (int)pui::Icono::REFRESCAR);
        draw::pill(f, W / 2 + 6, bottom - 42, W / 2 - 18, 32, "Ver redes", theme::PAGE, theme::TEXT);
    } else {
        spinner(f, cx, cy, 20, now, theme::SEND);
        pui::textoCentrado(L, cx, cy + 34, "Conectando\xE2\x80\xA6", theme::TEXT, pui::Estilo::TITULO);
        pui::textoCentrado(L, cx, cy + 58, msg.c_str(), theme::META, pui::Estilo::PEQ, W - 24);
        char s[32];
        snprintf(s, sizeof s, "%u s", (unsigned)((now - testAt_) / 1000));
        pui::textoCentrado(L, cx, cy + 74, s, theme::META, pui::Estilo::PEQ);
    }
}

void WifiScreen::render(Frame& f, uint32_t now) {
    switch (phase_) {
        case Phase::LIST: renderList(f, now); break;
        case Phase::TYPING: renderTyping(f, now); break;
        case Phase::TESTING: renderTesting(f, now); break;
    }
    dirty_ = false;
}
