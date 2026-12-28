/*
 * PrefsData.h — Preferencias de la pantalla: valores, limites y saneado.
 * Puro (sin Arduino): se prueba en el PC. El guardado en NVS esta en Prefs.
 * (Las credenciales y el modo de activacion siguen en settings.h.)
 */
#ifndef STORAGE_PREFS_DATA_H
#define STORAGE_PREFS_DATA_H

#include <stdint.h>

constexpr uint16_t PREFS_MAGIC   = 0x5033;   /* "P3": pantalla de la v3 */
constexpr uint8_t  PREFS_VERSION = 1;

struct PrefsData {
    uint16_t magic       = PREFS_MAGIC;
    uint8_t  version     = PREFS_VERSION;
    bool     showMs      = false;  /* lo que tardo cada orden, bajo la respuesta   */
    bool     serialEcho  = true;   /* copia el chat por serie                     */
    bool     autoCap     = true;   /* mayuscula al empezar una frase              */
    int8_t   tzHoras     = -5;     /* zona horaria para la hora por NTP (UTC-5)   */
};

namespace limits {
constexpr int8_t kTzMin = -12, kTzMax = 14;
}  // namespace limits

/* Lleva cada campo a su rango. true si algo cambio. */
bool sanitize(PrefsData& s);
/* Suma `steps` horas a la zona y la deja en rango. */
int8_t stepTz(int8_t v, int steps);

#endif  // STORAGE_PREFS_DATA_H
