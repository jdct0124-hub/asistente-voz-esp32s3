/*
 * App.h — Arranque (pantalla, PSRAM, tactil, ajustes, modelo) y bucle.
 */
#ifndef APP_H
#define APP_H

namespace app {

void setup();
void loop();

/* v5: arranque en modo seguro tras varios reinicios malos seguidos (Historial.h):
 * salidas apagadas, sin voz ni modelo; solo pantalla y web. */
bool modoSeguro();
/* Causas de los ultimos reinicios, la mas nueva primero ("PANIC, encendido, ..."). */
void causasReinicio(char* out, unsigned cap);

}  // namespace app

#endif  // APP_H
