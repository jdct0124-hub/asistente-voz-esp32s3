/*
 * Ui.h — Gestor de pantallas (corre en loopTask, core 1).
 *
 *   [ Chat | Equipos | Estado | Ajustes ]   barra de pestanas abajo (como la web)
 *                                 └──> CALIBRAR TACTIL
 *   icono QR de la cabecera  ──> QR DE LA WEB (toca para volver)
 *
 * Ui lee el tactil y lo traduce a gestos: apoyar (onDown), mover (onMove),
 * mantener (onHold), toque (onTap, al levantar sin haber arrastrado) y
 * arrastre vertical (onDrag) para desplazar listas. Las pestanas las atiende
 * Ui. Las pantallas dibujan en el Frame; Ui solo envia el fotograma cuando la
 * pantalla lo pide.
 */
#ifndef UI_H
#define UI_H

#include <stdint.h>

#include "../display/Frame.h"

enum class ScreenId : uint8_t { CHAT, DEVICES, STATUS, SETTINGS, CALIB, QR, WIFI, RELOJ, RUTINAS, NUEVO_EQUIPO, EQUIPO };

constexpr int16_t TAB_H = 28;   /* barra de pestanas */

class Screen {
public:
    virtual ~Screen() = default;
    virtual void enter(uint32_t) {}
    virtual void leave() {}
    virtual void update(uint32_t) {}                     /* cada vuelta */
    virtual bool needsRender(uint32_t now) = 0;
    virtual void render(Frame& f, uint32_t now) = 0;
    virtual bool rawTouch() const { return false; }      /* lee el tactil por su cuenta */
    virtual bool showTabs() const { return true; }       /* barra de pestanas abajo */
    virtual int16_t qrButtonCx() const { return -1; }    /* x del icono QR en la cabecera; -1 = sin el */
    virtual void onDown(int16_t, int16_t, uint32_t) {}
    virtual void onMove(int16_t, int16_t, uint32_t) {}
    virtual void onHold(uint32_t) {}
    virtual void onTap(int16_t, int16_t, uint32_t) {}
    virtual void onRelease() {}                          /* tras toque o arrastre */
    virtual bool canDrag(int16_t, int16_t) const { return false; }
    virtual void onDrag(int16_t) {}
};

namespace ui {

void     begin();
void     loop();
void     go(ScreenId id);
void     back();            /* a la pantalla de antes del QR */
ScreenId current();
void     requestRender();   /* algo externo cambio (p. ej. ajustes por serie) */
void     refreshTheme();    /* vuelve a aplicar el tema de las preferencias (v3.4) */
void     sleepNow();        /* muestra ya el reloj de reposo */
void     wake();            /* del reloj a la pantalla de antes */
void     injectTap(int16_t x, int16_t y);   /* toque simulado (orden /toque) */

}  // namespace ui

#endif  // UI_H
