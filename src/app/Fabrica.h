/*
 * Fabrica.h — Restablecer de fabrica, numero de serie y prueba de fabrica (v5).
 *
 * Restablecer (M1): borra TODA la NVS (WiFi, tokens, ajustes, sesiones web,
 * calibracion, historial) y devices.json / rutinas.json, y reinicia en portal.
 * Se pide desde Ajustes (dos toques), desde la web o manteniendo BOOT 10 s.
 *
 * Prueba de fabrica: comprueba en menos de 30 s lo que se puede comprobar
 * solo (PSRAM, flash, pantalla, tactil, microfono, salidas) y lo deja por
 * serie con el numero de serie, para el registro de la linea.
 */
#ifndef APP_FABRICA_H
#define APP_FABRICA_H

#include <stdint.h>

namespace fabrica {

void        restablecer();            /* no vuelve: reinicia */
void        vigilarBoton(uint32_t now);   /* BOOT (GPIO 0) 10 s -> restablecer */
const char* numeroSerie();            /* "AV-1A2B3C", de la MAC de fabrica */
void        prueba();                 /* informe por serie; las salidas parpadean */

}  // namespace fabrica

#endif  // APP_FABRICA_H
