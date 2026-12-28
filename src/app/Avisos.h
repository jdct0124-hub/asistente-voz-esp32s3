/*
 * Avisos.h — Problemas detectados al arrancar que el usuario debe ver
 * (p. ej. un dispositivo de v3 cableado en un pin que ahora usa la pantalla).
 * Se muestran en la pestana ESTADO y por serie. Solo loopTask.
 */
#ifndef APP_AVISOS_H
#define APP_AVISOS_H

namespace avisos {

void        add(const char* utf8);   /* se copia; maximo 6 */
int         count();
const char* get(int i);

}  // namespace avisos

#endif  // APP_AVISOS_H
