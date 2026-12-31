/*
 * Rutinas.h — Las rutinas guardadas: /rutinas.json en LittleFS, ejecucion y
 * programador. Solo desde loopTask (igual que command_engine).
 */
#ifndef RUTINAS_RUTINAS_H
#define RUTINAS_RUTINAS_H

#include <stddef.h>
#include <stdint.h>

#include "Rutina.h"

namespace rutinas {

void begin();                              /* lee el JSON (LittleFS ya montado por Devices) */
void loop();                               /* lanza las que tocan, una vez por minuto */

int           count();
const Rutina& get(int i);
bool          guardar(int i, const Rutina& r);   /* i == count(): nueva. Sanea y guarda */
bool          borrar(int i);
bool          setActiva(int i, bool on);
uint32_t      revision();                  /* cambia con cada cambio o ejecucion */

struct Resultado {
    int  hechas = 0, total = 0;
    char resumen[140] = "";
};
/* Ejecuta sus ordenes con command_engine y lo apunta en el chat. */
Resultado ejecutar(int i, const char* motivo);
/* Si la frase pide una rutina ("buenas noches", "activa la rutina ..."), la
 * ejecuta y devuelve true; si no, false y no hace nada. */
bool porVoz(const char* frase, Resultado& out);

}  // namespace rutinas

#endif  // RUTINAS_RUTINAS_H
