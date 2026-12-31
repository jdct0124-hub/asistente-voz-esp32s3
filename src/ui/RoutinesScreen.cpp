#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "../../command_engine.h"
#include "../../devices.h"
#include "../chat/Conversation.h"
#include "../chat/Utf8Text.h"
#include "../display/Theme.h"
#include "../rutinas/Rutinas.h"
#include "Draw.h"
#include "Screens.h"

/*
 * RUTINAS (v3.4): Ajustes > Rutinas.
 *
 *   LISTA     tarjetas: nombre, horario, interruptor (activa) y ▶ (ejecutar ya).
 *             Tocar la tarjeta la edita; "+ Nueva rutina" al final.
 *   EDITAR    nombre, "a una hora" con hora, minutos y dias, y las acciones
 *             (una orden por fila, ✕ la quita). Probar / Guardar / Borrar.
 *   ELEGIR    acciones sugeridas a partir de los equipos ("Apagar todo",
 *             "Encender Lampara", "Lampara al 50%", "Lampara en azul"...) o
 *             "Escribir una orden...", que abre el teclado.
 *   ESCRIBIR  teclado para el nombre o una orden libre.
 *
 * Las acciones son frases de command_engine: "probar" las ejecuta tal cual,
 * asi se ve enseguida si el asistente las entiende.
 */

namespace {

constexpr int16_t W = SCREEN_W, H = SCREEN_H;
constexpr int16_t kTop = HEADER_H, kBottom = H - TAB_H;
constexpr int16_t kCardH = 54, kCardGap = 8;
constexpr uint32_t kToastMs = 2600, kArmMs = 3000;

/* filas del editor */
enum class Fila : uint8_t { NOMBRE, CON_HORA, HORA, DIAS, SEC_ACC, ACCION, ADD, BOTONES, BORRAR };

/* "Probar": la orden de verdad, como la ejecutaria la rutina */
bool ejecutaOrden(const char* orden) { return CommandEngine::run(String(orden), "rutina").ok; }

/* acciones sugeridas: lo que se ve y la orden que se guarda */
struct Sugerencia {
    char etiqueta[48];
    char orden[56];
};
constexpr int kMaxSug = 40;
Sugerencia s_sug[kMaxSug];
int        s_nSug = 0;

void sugiere(const char* etiqueta, const char* orden) {
    if (s_nSug >= kMaxSug) return;
    strlcpy(s_sug[s_nSug].etiqueta, etiqueta, sizeof s_sug[0].etiqueta);
    strlcpy(s_sug[s_nSug].orden, orden, sizeof s_sug[0].orden);
    s_nSug++;
}

void armaSugerencias() {
    s_nSug = 0;
    sugiere("Apagar todo", "apaga todo");
    sugiere("Encender todo", "enciende todo");
    char e[48], o[56];
    for (uint8_t i = 0; i < Devices::count(); i++) {
        const Device& d = *Devices::get(i);
        if (d.type == DT_CURTAIN) {
            snprintf(e, sizeof e, "Abrir %s", d.name), snprintf(o, sizeof o, "abre %s", d.name), sugiere(e, o);
            snprintf(e, sizeof e, "Cerrar %s", d.name), snprintf(o, sizeof o, "cierra %s", d.name), sugiere(e, o);
            continue;
        }
        snprintf(e, sizeof e, "Encender %s", d.name), snprintf(o, sizeof o, "enciende %s", d.name), sugiere(e, o);
        snprintf(e, sizeof e, "Apagar %s", d.name), snprintf(o, sizeof o, "apaga %s", d.name), sugiere(e, o);
        if (d.caps & (CAP_BRIGHTNESS | CAP_SPEED))
            for (int p : {25, 50, 100}) {
                snprintf(e, sizeof e, "%s al %d%%", d.name, p);
                snprintf(o, sizeof o, "pon %s al %d%%", d.name, p);
                sugiere(e, o);
            }
        if (d.caps & CAP_COLOR)
            for (const char* c : {"azul", "rojo", "verde", "blanco c\xC3\xA1lido"}) {
                snprintf(e, sizeof e, "%s en %s", d.name, c);
                snprintf(o, sizeof o, "pon %s en %s", d.name, c);
                sugiere(e, o);
            }
    }
}

const char kDiaLetra[7][2] = {"L", "M", "X", "J", "V", "S", "D"};

}  // namespace

/* ── estado ───────────────────────────────────────────────────────────── */

void RoutinesScreen::enter(uint32_t) {
    phase_ = Phase::LIST;
    scroll_ = 0;
    pressed_ = -1;
    armed_ = false;
    dirty_ = true;
}

bool RoutinesScreen::needsRender(uint32_t now) {
    if (rutinas::revision() != seenRev_) {
        seenRev_ = rutinas::revision();
        dirty_ = true;
    }
    if (toastUntil_ && now >= toastUntil_) {
        toastUntil_ = 0;
        dirty_ = true;
    }
    if (armed_ && now >= armedUntil_) {
        armed_ = false;
        dirty_ = true;
    }
    if (phase_ == Phase::TYPE && now / 500 != blink_) {
        blink_ = now / 500;
        dirty_ = true;
    }
    return dirty_;
}

void RoutinesScreen::toast(const char* msg, uint32_t now) {
    strlcpy(toast_, msg, sizeof toast_);
    toastUntil_ = now + kToastMs;
}

int RoutinesScreen::items(Item_* out) const {
    int n = 0;
    out[n++] = Item_{(uint8_t)Fila::NOMBRE, 0, 34};
    out[n++] = Item_{(uint8_t)Fila::CON_HORA, 0, 34};
    if (edit_.conHora) {
        out[n++] = Item_{(uint8_t)Fila::HORA, 0, 38};
        out[n++] = Item_{(uint8_t)Fila::DIAS, 0, 40};
    }
    out[n++] = Item_{(uint8_t)Fila::SEC_ACC, 0, 24};
    for (int i = 0; i < edit_.n; i++) out[n++] = Item_{(uint8_t)Fila::ACCION, (int8_t)i, 32};
    if (edit_.n < rutinas::kMaxAcciones) out[n++] = Item_{(uint8_t)Fila::ADD, 0, 34};
    out[n++] = Item_{(uint8_t)Fila::BOTONES, 0, 46};
    if (editIdx_ < rutinas::count()) out[n++] = Item_{(uint8_t)Fila::BORRAR, 0, 34};
    return n;
}

int32_t RoutinesScreen::contentHeight() const {
    switch (phase_) {
        case Phase::LIST: return kCardGap + (rutinas::count() + 1) * (kCardH + kCardGap);
        case Phase::PICK: return (s_nSug + 1) * 34;
        case Phase::EDIT: {
            Item_ it[24];
            const int n = items(it);
            int32_t h = 6;
            for (int i = 0; i < n; i++) h += it[i].h;
            return h;
        }
        default: return 0;
    }
}

void RoutinesScreen::clampScroll() {
    const int32_t vista = kBottom - kTop, total = contentHeight();
    const int32_t maxS = total > vista ? total - vista : 0;
    if (scroll_ > maxS) scroll_ = maxS;
    if (scroll_ < 0) scroll_ = 0;
}

void RoutinesScreen::startEdit(int idx) {
    editIdx_ = idx;
    if (idx < rutinas::count()) edit_ = rutinas::get(idx);
    else {
        edit_ = rutinas::Rutina();
        snprintf(edit_.nombre, sizeof edit_.nombre, "Rutina %d", rutinas::count() + 1);
    }
    phase_ = Phase::EDIT;
    scroll_ = 0;
    armed_ = false;
}

void RoutinesScreen::startType(bool nombre) {
    typingName_ = nombre;
    if (nombre) strlcpy(buf_, edit_.nombre, sizeof buf_);
    else buf_[0] = '\0';
    len_ = strlen(buf_);
    kb_.setLayer(kb::Layer::LETTERS);
    kb_.setShift(len_ == 0 ? kb::Shift::ONCE : kb::Shift::OFF);
    pressed_ = -1;
    phase_ = Phase::TYPE;
}

/* ── tactil ───────────────────────────────────────────────────────────── */

void RoutinesScreen::onDown(int16_t x, int16_t y, uint32_t now) {
    if (phase_ == Phase::TYPE) {
        if (y >= kb_.origin()) {
            pressed_ = kb_.hit(x, y);
            if (pressed_ >= 0 && kb_.key(pressed_).action == kb::Action::BACKSPACE) {
                len_ = text::popCodepoint(buf_, len_);
                repeatAt_ = now + 450;
            }
        }
    } else {
        downY_ = y;
        pressed_ = y >= kTop && y < kBottom ? (int)(y - kTop + scroll_) : -1;   /* y del contenido */
    }
    dirty_ = true;
}

void RoutinesScreen::onMove(int16_t x, int16_t y, uint32_t) {
    if (phase_ != Phase::TYPE || pressed_ < 0 || kb_.key(pressed_).action == kb::Action::BACKSPACE) return;
    const int k = kb_.hit(x, y);
    if (k >= 0 && k != pressed_ && kb_.key(k).action != kb::Action::BACKSPACE) {
        pressed_ = k;
        dirty_ = true;
    }
}

void RoutinesScreen::onHold(uint32_t now) {
    if (phase_ != Phase::TYPE || pressed_ < 0 || kb_.key(pressed_).action != kb::Action::BACKSPACE) return;
    if ((int32_t)(now - repeatAt_) < 0) return;
    len_ = text::popCodepoint(buf_, len_);
    repeatAt_ = now + 80;
    dirty_ = true;
}

void RoutinesScreen::onRelease() {
    pressed_ = -1;
    dirty_ = true;
}

bool RoutinesScreen::canDrag(int16_t, int16_t y) const { return phase_ != Phase::TYPE && y >= kTop && y < kBottom; }

void RoutinesScreen::onDrag(int16_t dy) {
    scroll_ -= dy;
    clampScroll();
    pressed_ = -1;
    dirty_ = true;
}

void RoutinesScreen::onTap(int16_t x, int16_t y, uint32_t now) {
    dirty_ = true;
    if (y < HEADER_H && phase_ != Phase::TYPE) {
        if (x < 120) {   /* atras */
            if (phase_ == Phase::LIST) ui::go(ScreenId::SETTINGS);
            else if (phase_ == Phase::PICK) phase_ = Phase::EDIT;
            else { phase_ = Phase::LIST; scroll_ = 0; }   /* editar: atras = descartar */
        } else if (phase_ == Phase::LIST && x >= W - 44 && rutinas::count() < rutinas::kMax) {
            startEdit(rutinas::count());
        }
        return;
    }
    switch (phase_) {
        case Phase::LIST: tapList(x, y, now); break;
        case Phase::EDIT: tapEdit(x, y, now); break;
        case Phase::PICK: tapPick(y); break;
        case Phase::TYPE: tapType(x, y, now); break;
    }
}

void RoutinesScreen::tapList(int16_t x, int16_t y, uint32_t now) {
    const int32_t cy = y - kTop + scroll_ - kCardGap;
    if (cy < 0) return;
    const int i = (int)(cy / (kCardH + kCardGap));
    if (cy % (kCardH + kCardGap) >= kCardH) return;   /* el hueco entre tarjetas */
    if (i == rutinas::count()) {
        if (i < rutinas::kMax) startEdit(i);
        return;
    }
    if (i > rutinas::count()) return;
    if (x >= W - 52) {   /* ▶ ejecutar ya */
        const rutinas::Resultado r = rutinas::ejecutar(i, "a mano");
        conversation::addSystem(r.resumen);
        toast(r.resumen, now);
        return;
    }
    if (x >= W - 100) {   /* interruptor: activa o no su horario */
        rutinas::setActiva(i, !rutinas::get(i).activa);
        return;
    }
    startEdit(i);
}

void RoutinesScreen::tapEdit(int16_t x, int16_t y, uint32_t now) {
    Item_ it[24];
    const int n = items(it);
    int32_t top = kTop + 6 - scroll_;
    for (int k = 0; k < n; k++) {
        if (y >= top && y < top + it[k].h) {
            const int16_t ry = (int16_t)(y - top);
            switch ((Fila)it[k].tipo) {
                case Fila::NOMBRE: startType(true); return;
                case Fila::CON_HORA: edit_.conHora = !edit_.conHora; clampScroll(); return;
                case Fila::HORA: {
                    if (abs(x - 150) <= 15) edit_.hora = (uint8_t)((edit_.hora + 23) % 24);
                    else if (abs(x - 206) <= 15) edit_.hora = (uint8_t)((edit_.hora + 1) % 24);
                    else if (abs(x - 240) <= 15) edit_.minuto = (uint8_t)((edit_.minuto + 55) % 60);
                    else if (abs(x - 296) <= 15) edit_.minuto = (uint8_t)((edit_.minuto + 5) % 60);
                    edit_.minuto = (uint8_t)(edit_.minuto - edit_.minuto % 5);   /* de 5 en 5 */
                    return;
                }
                case Fila::DIAS: {
                    const int d = (x - 14) / 42;
                    if (d >= 0 && d < 7) edit_.dias ^= (uint8_t)(1u << d);
                    return;
                }
                case Fila::ACCION:
                    if (x >= W - 48) rutinas::quitarAccion(edit_, it[k].idx);
                    return;
                case Fila::ADD:
                    armaSugerencias();
                    phase_ = Phase::PICK;
                    scroll_ = 0;
                    return;
                case Fila::BOTONES:
                    if (ry < 6 || ry > 40) return;
                    if (x < W / 2) {   /* probar: ejecuta las ordenes tal cual, sin guardar */
                        int ok = 0;
                        for (int a = 0; a < edit_.n; a++) ok += ejecutaOrden(edit_.acciones[a]);
                        char m[64];
                        snprintf(m, sizeof m, "Prueba: %d de %d \xC3\xB3rdenes hechas", ok, edit_.n);
                        toast(m, now);
                    } else if (edit_.nombre[0]) {
                        if (rutinas::guardar(editIdx_, edit_)) {
                            toast("Rutina guardada", now);
                            phase_ = Phase::LIST;
                            scroll_ = 0;
                        } else {
                            toast("No se pudo guardar", now);
                        }
                    }
                    return;
                case Fila::BORRAR:
                    if (!armed_) {
                        armed_ = true;
                        armedUntil_ = now + kArmMs;
                        return;
                    }
                    armed_ = false;
                    rutinas::borrar(editIdx_);
                    toast("Rutina borrada", now);
                    phase_ = Phase::LIST;
                    scroll_ = 0;
                    return;
                default: return;
            }
        }
        top += it[k].h;
    }
}

void RoutinesScreen::tapPick(int16_t y) {
    const int i = (int)((y - kTop + scroll_) / 34);
    if (i < 0) return;
    if (i == s_nSug) { startType(false); return; }   /* Escribir una orden... */
    if (i < s_nSug) rutinas::agregarAccion(edit_, s_sug[i].orden);
    phase_ = Phase::EDIT;
}

void RoutinesScreen::tapType(int16_t, int16_t y, uint32_t now) {
    if (y < kb_.origin() || pressed_ < 0 || kb_.key(pressed_).action == kb::Action::BACKSPACE) return;
    char out[8];
    switch (kb_.press(pressed_, out, sizeof out, now)) {
        case kb::Action::CHAR:
        case kb::Action::SPACE: {
            const size_t n = strlen(out), cap = typingName_ ? rutinas::kNombre - 1 : rutinas::kAccion - 1;
            if (len_ + n <= cap) {
                memcpy(buf_ + len_, out, n + 1);
                len_ += n;
            }
            break;
        }
        case kb::Action::SEND:
            if (len_ == 0) break;
            if (typingName_) strlcpy(edit_.nombre, buf_, sizeof edit_.nombre);
            else rutinas::agregarAccion(edit_, buf_);
            phase_ = Phase::EDIT;
            break;
        case kb::Action::HIDE: phase_ = Phase::EDIT; break;
        default: break;
    }
}

/* ── dibujo ───────────────────────────────────────────────────────────── */

void RoutinesScreen::renderHeader(Frame& f, const char* title, const char* sub, bool plus) {
    f.fillRect(0, 0, W, HEADER_H, theme::HEADER);
    draw::backArrow(f, 16, 17, theme::HEADER_TEXT);
    if (sub) {
        draw::text(f, 32, 2, title, theme::HEADER_TEXT, pui::Estilo::MEDIO_N, W - 84);
        draw::text(f, 32, 20, sub, theme::HEADER_SUB, pui::Estilo::PEQ, W - 84);
    } else {
        draw::text(f, 32, 8, title, theme::HEADER_TEXT, pui::Estilo::TITULO, W - 84);
    }
    if (plus) draw::icon(f, pui::Icono::MAS, W - 22, 17, theme::HEADER_TEXT, 24);
}

void RoutinesScreen::renderList(Frame& f) {
    f.fillRect(0, kTop, W, kBottom - kTop, theme::SURFACE);
    pui::Lienzo L = draw::lienzo(f);
    char horario[48];
    const int n = rutinas::count();
    for (int i = 0; i <= n; i++) {
        const int32_t y = kTop + kCardGap + i * (kCardH + kCardGap) - scroll_;
        if (y + kCardH <= kTop || y >= kBottom) continue;
        const int16_t yy = (int16_t)y;
        if (i == n) {   /* + Nueva rutina */
            if (n >= rutinas::kMax) continue;
            pui::marcoRedondeado(L, 8, yy, W - 16, kCardH, 12, 1.5f, theme::SWITCH_OFF);
            draw::icon(f, pui::Icono::MAS, W / 2 - 52, yy + kCardH / 2, theme::SECTION, 16);
            pui::texto(L, W / 2 - 38, yy + 20, "Nueva rutina", theme::SECTION, pui::Estilo::MEDIO_N);
            continue;
        }
        const rutinas::Rutina& r = rutinas::get(i);
        draw::card(f, 8, yy, W - 16, kCardH, 12, theme::PAGE);
        pui::circulo(L, 30, yy + kCardH / 2, 14, r.activa && r.conHora ? theme::ROUND_HI : theme::ROUND_BTN);
        draw::icon(f, r.conHora ? pui::Icono::RELOJ : pui::Icono::MIC, 30, yy + kCardH / 2,
                   r.activa && r.conHora ? theme::SECTION : theme::ICON_OFF, 16);
        pui::texto(L, 52, yy + 10, r.nombre, theme::TEXT, pui::Estilo::MEDIO_N, W - 170);
        rutinas::textoHorario(r, horario, sizeof horario);
        char linea[72];
        snprintf(linea, sizeof linea, "%s \xC2\xB7 %u %s", horario, r.n, r.n == 1 ? "orden" : "\xC3\xB3rdenes");
        pui::texto(L, 52, yy + 30, linea, theme::META, pui::Estilo::PEQ, W - 170);
        draw::toggle(f, W - 96, yy + 18, r.activa);
        pui::circulo(L, W - 30, yy + kCardH / 2, 15, theme::SEND);
        draw::icon(f, pui::Icono::PLAY, W - 29, yy + kCardH / 2, theme::HEADER_TEXT, 16);
    }
    if (n == 0) {
        pui::textoCentrado(L, W / 2, kTop + 92, "Una rutina hace varias cosas de una vez:", theme::META, pui::Estilo::PEQ);
        pui::textoCentrado(L, W / 2, kTop + 106, "a su hora, con \xE2\x96\xB8 o diciendo su nombre", theme::META,
                           pui::Estilo::PEQ);
        pui::textoCentrado(L, W / 2, kTop + 124, "(\xC2\xAB" "buenas noches\xC2\xBB apaga todo)", theme::META,
                           pui::Estilo::PEQ);
    }
    char sub[32];
    snprintf(sub, sizeof sub, "%d de %d", n, rutinas::kMax);
    renderHeader(f, "Rutinas", sub, n < rutinas::kMax);
}

void RoutinesScreen::renderEdit(Frame& f) {
    f.fillRect(0, kTop, W, kBottom - kTop, theme::PAGE);
    pui::Lienzo L = draw::lienzo(f);
    Item_ it[24];
    const int n = items(it);
    int32_t top = kTop + 6 - scroll_;
    char v[24];
    for (int k = 0; k < n; k++) {
        const int16_t h = it[k].h;
        if (top + h > kTop && top < kBottom) {
            const int16_t y = (int16_t)top;
            switch ((Fila)it[k].tipo) {
                case Fila::NOMBRE:
                    pui::texto(L, 12, y + 10, "Nombre", theme::META, pui::Estilo::PEQ);
                    pui::textoDerecha(L, W - 30, y + 9, edit_.nombre, theme::TEXT, pui::Estilo::MEDIO_N);
                    draw::icon(f, pui::Icono::ADELANTE, W - 16, y + 17, theme::SWITCH_OFF, 16);
                    break;
                case Fila::CON_HORA:
                    pui::texto(L, 12, y + 9, "A una hora", theme::TEXT, pui::Estilo::MEDIO);
                    draw::toggle(f, W - 48, y + 8, edit_.conHora);
                    break;
                case Fila::HORA:
                    pui::texto(L, 12, y + 12, "Hora", theme::TEXT, pui::Estilo::MEDIO);
                    draw::roundButton(f, 150, y + 19, '-', false);
                    snprintf(v, sizeof v, "%02u", edit_.hora);
                    pui::textoCentrado(L, 178, y + 10, v, theme::TEXT, pui::Estilo::TITULO);
                    draw::roundButton(f, 206, y + 19, '+', false);
                    pui::textoCentrado(L, 223, y + 10, ":", theme::TEXT, pui::Estilo::TITULO);
                    draw::roundButton(f, 240, y + 19, '-', false);
                    snprintf(v, sizeof v, "%02u", edit_.minuto);
                    pui::textoCentrado(L, 268, y + 10, v, theme::TEXT, pui::Estilo::TITULO);
                    draw::roundButton(f, 296, y + 19, '+', false);
                    break;
                case Fila::DIAS:
                    for (int d = 0; d < 7; d++) {
                        const int cx = 35 + d * 42, cy = y + 20;
                        const bool on = edit_.dias & (1u << d);
                        if (on) pui::circulo(L, cx, cy, 15, theme::SEND);
                        else pui::anillo(L, cx, cy, 15, 1.5f, theme::SWITCH_OFF);
                        pui::textoCentrado(L, cx, cy - 6, kDiaLetra[d], on ? theme::HEADER_TEXT : theme::META,
                                           pui::Estilo::PEQ_N);
                    }
                    break;
                case Fila::SEC_ACC:
                    pui::texto(L, 12, y + 9, "ACCIONES", theme::SECTION, pui::Estilo::PEQ_N);
                    break;
                case Fila::ACCION:
                    pui::circulo(L, 20, y + 16, 3, theme::SEND);
                    pui::texto(L, 32, y + 10, edit_.acciones[it[k].idx], theme::TEXT, pui::Estilo::PEQ, W - 84);
                    draw::icon(f, pui::Icono::CERRAR, W - 24, y + 16, theme::DANGER, 16);
                    break;
                case Fila::ADD:
                    draw::icon(f, pui::Icono::MAS, 20, y + 17, theme::SECTION, 16);
                    pui::texto(L, 34, y + 11, "A\xC3\xB1" "adir acci\xC3\xB3n", theme::SECTION, pui::Estilo::PEQ_N);
                    break;
                case Fila::BOTONES:
                    draw::pill(f, 12, y + 8, W / 2 - 18, 32, "Probar", theme::ROUND_BTN, theme::TEXT,
                               (int)pui::Icono::PLAY);
                    draw::pill(f, W / 2 + 6, y + 8, W / 2 - 18, 32, "Guardar", theme::SEND, theme::HEADER_TEXT,
                               (int)pui::Icono::CHECK);
                    break;
                case Fila::BORRAR:
                    draw::icon(f, pui::Icono::PAPELERA, 20, y + 17, theme::DANGER, 16);
                    pui::texto(L, 34, y + 11, armed_ ? "\xC2\xBFSeguro? Toca otra vez" : "Borrar rutina", theme::DANGER,
                               pui::Estilo::PEQ_N);
                    break;
            }
            if (it[k].tipo != (uint8_t)Fila::SEC_ACC && it[k].tipo != (uint8_t)Fila::BOTONES)
                f.drawFastHLine(12, y + h - 1, W - 24, theme::DIVIDER);
        }
        top += h;
    }
    renderHeader(f, editIdx_ < rutinas::count() ? "Editar rutina" : "Nueva rutina", "atr\xC3\xA1s = descartar", false);
}

void RoutinesScreen::renderPick(Frame& f) {
    f.fillRect(0, kTop, W, kBottom - kTop, theme::PAGE);
    pui::Lienzo L = draw::lienzo(f);
    for (int i = 0; i <= s_nSug; i++) {
        const int32_t y = kTop + i * 34 - scroll_;
        if (y + 34 <= kTop || y >= kBottom) continue;
        const int16_t yy = (int16_t)y;
        if (i == s_nSug) {
            draw::icon(f, pui::Icono::BORRAR, 22, yy + 17, theme::SECTION, 16);
            pui::texto(L, 40, yy + 11, "Escribir una orden\xE2\x80\xA6", theme::SECTION, pui::Estilo::PEQ_N);
            continue;
        }
        pui::texto(L, 40, yy + 9, s_sug[i].etiqueta, theme::TEXT, pui::Estilo::MEDIO, W - 60);
        draw::icon(f, i < 2 ? pui::Icono::POWER : pui::Icono::EQUIPOS, 22, yy + 17, theme::META, 16);
        f.drawFastHLine(40, yy + 33, W - 52, theme::DIVIDER);
    }
    renderHeader(f, "A\xC3\xB1" "adir acci\xC3\xB3n", "elige una o escr\xC3\xAD" "bela", false);
}

void RoutinesScreen::renderType(Frame& f) {
    f.fillRect(0, HEADER_H, W, kb_.origin() - HEADER_H, theme::SURFACE);
    f.fillRect(0, 0, W, HEADER_H, theme::HEADER);
    draw::text(f, 12, 8, typingName_ ? "Nombre de la rutina" : "Escribe la orden", theme::HEADER_TEXT,
               pui::Estilo::TITULO);
    draw::card(f, 8, HEADER_H + 10, W - 16, 34, 10, theme::PAGE);
    pui::Lienzo L = draw::lienzo(f);
    const char* desde = buf_;
    while (*desde && pui::ancho(desde, pui::Estilo::MEDIO) > W - 48) pui::siguiente(desde);
    int fin = 20;
    if (len_ == 0)
        pui::texto(L, 20, HEADER_H + 20, typingName_ ? "Buenas noches" : "pon la tira en azul", theme::PLACEHOLDER,
                   pui::Estilo::MEDIO);
    else fin = pui::texto(L, 20, HEADER_H + 20, desde, theme::TEXT, pui::Estilo::MEDIO);
    if (blink_ % 2 == 0) f.fillRect(fin + 1, HEADER_H + 19, 2, 15, theme::CURSOR);
    pui::texto(L, 14, HEADER_H + 54,
               typingName_ ? "Di este nombre y la rutina se ejecuta." : "Como se la dir\xC3\xAD" "as al asistente.",
               theme::META, pui::Estilo::PEQ, W - 28);
    draw::keyboard(f, kb_, pressed_, len_ > 0);
}

void RoutinesScreen::render(Frame& f, uint32_t) {
    clampScroll();
    switch (phase_) {
        case Phase::LIST: renderList(f); break;
        case Phase::EDIT: renderEdit(f); break;
        case Phase::PICK: renderPick(f); break;
        case Phase::TYPE: renderType(f); break;
    }
    if (toastUntil_ && phase_ != Phase::TYPE) {   /* aviso flotante abajo */
        pui::Lienzo L = draw::lienzo(f);
        const int w = pui::ancho(toast_, pui::Estilo::PEQ_N) + 28;
        const int tw = w > W - 16 ? W - 16 : w;
        pui::rectRedondeado(L, (W - tw) / 2, kBottom - 40, tw, 30, 15, theme::TEXT, 235);
        pui::textoCentrado(L, W / 2, kBottom - 30, toast_, theme::PAGE, pui::Estilo::PEQ_N, tw - 20);
    }
    dirty_ = false;
}
