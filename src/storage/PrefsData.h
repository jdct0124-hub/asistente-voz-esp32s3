/*
 * PrefsData.h — Preferencias de la pantalla y del LLM: valores, limites y saneado.
 * Puro (sin Arduino): se prueba en el PC. El guardado en NVS esta en Prefs.
 * (Las credenciales y el modo de activacion siguen en settings.h.)
 *
 * v5: un solo formato para los dos perfiles (con y sin LLM). Los bloques que
 * guardaban la v3 ("P3") y la v4 ("JV") se convierten con migrate().
 */
#ifndef STORAGE_PREFS_DATA_H
#define STORAGE_PREFS_DATA_H

#include <stddef.h>
#include <stdint.h>

#include "../config/Perfil.h"

constexpr uint16_t PREFS_MAGIC   = 0x4156;   /* "AV" */
constexpr uint8_t  PREFS_VERSION = 2;

struct PrefsData {
    uint16_t magic       = PREFS_MAGIC;
    uint8_t  version     = PREFS_VERSION;
    float    temperature = 0.7f;   /* charla: 0 = siempre lo mas probable (las ordenes van siempre sin azar) */
    float    topp        = 0.9f;   /* muestreo por nucleo                         */
    uint16_t maxTokens   = 64;     /* tokens por respuesta (una orden son ~10)    */
    float    confMin     = 0.6f;   /* por debajo, se prueban antes las reglas     */
    bool     useLlm      = true;   /* false = solo el motor de reglas             */
    bool     showStats   = CON_LLM != 0;   /* bajo cada respuesta: ms, o LLM y confianza */
    bool     serialEcho  = true;   /* copia el chat por serie                     */
    bool     autoCap     = true;   /* mayuscula al empezar una frase              */
    int8_t   tzHoras     = -5;     /* zona horaria para la hora por NTP (UTC-5)   */
};

namespace limits {
constexpr float    kTempMin = 0.0f, kTempMax = 1.5f, kTempStep = 0.1f;
constexpr float    kToppMin = 0.5f, kToppMax = 1.0f, kToppStep = 0.05f;
constexpr uint16_t kTokMin = 16, kTokMax = 192, kTokStep = 16;
constexpr float    kConfMin = 0.3f, kConfMax = 0.95f, kConfStep = 0.05f;
constexpr int8_t   kTzMin = -12, kTzMax = 14;
}  // namespace limits

/* Lleva cada campo a su rango (y corrige NaN). true si algo cambio. */
bool sanitize(PrefsData& s);
/* Suma `steps` pasos a un valor y lo deja en rango, redondeado al paso. */
float    stepTemperature(float v, int steps);
float    stepTopp(float v, int steps);
uint16_t stepMaxTokens(uint16_t v, int steps);
float    stepConfMin(float v, int steps);
int8_t   stepTz(int8_t v, int steps);

/* Convierte un bloque guardado (actual, de la v3 o de la v4) a PrefsData
 * saneado. false si no es ninguno de esos formatos. */
bool migrate(const void* blob, size_t len, PrefsData& out);
/* Mismos valores (campo a campo: el relleno del struct no cuenta). */
bool iguales(const PrefsData& a, const PrefsData& b);

#endif  // STORAGE_PREFS_DATA_H
