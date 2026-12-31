/*
 * Historial.h — Causas de los ultimos reinicios y decision de "modo seguro".
 *
 * Cada arranque anota su causa (esp_reset_reason). Si hay kMalosSeguidos
 * reinicios malos (panic, watchdog, brownout) sin que ninguno llegue a
 * kEstableMs de funcionamiento, el siguiente arranque es en MODO SEGURO:
 * salidas apagadas, sin voz ni modelo, solo pantalla y web, para poder
 * actualizar o restablecer en vez de quedarse en un bucle de reinicios.
 * Puro (sin Arduino): se guarda en NVS desde App y se prueba en el PC.
 */
#ifndef APP_HISTORIAL_H
#define APP_HISTORIAL_H

#include <stdint.h>

namespace historial {

constexpr int      kCausas = 8;
constexpr uint8_t  kMalosSeguidos = 3;
constexpr uint32_t kEstableMs = 120000;

struct Datos {
    uint32_t magic = 0x48495331;   /* "HIS1" */
    uint32_t arranques = 0;
    uint8_t  causas[kCausas] = {}; /* esp_reset_reason_t, la mas nueva en [ultima] */
    uint8_t  n = 0, ultima = 0;
    uint8_t  malosSeguidos = 0;
};

/* Anota el arranque. Devuelve true si toca arrancar en modo seguro. */
bool registrar(Datos& d, uint8_t causa, bool mala);
/* Ya lleva kEstableMs funcionando: el contador de malos vuelve a 0. */
void estable(Datos& d);
/* i = 0 la mas reciente. 0xFF si no hay tantas. */
uint8_t causa(const Datos& d, int i);
/* Datos leidos de NVS: false (y valores por defecto) si no son validos. */
bool sanear(Datos& d);

}  // namespace historial

#endif  // APP_HISTORIAL_H
