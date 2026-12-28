/*
 * SettingsData.h — Ajustes persistentes: valores, limites y saneado.
 * Puro (sin Arduino): se prueba en el PC. El guardado en NVS esta en Settings.
 */
#ifndef STORAGE_SETTINGS_DATA_H
#define STORAGE_SETTINGS_DATA_H

#include <stdint.h>

constexpr uint16_t SETTINGS_MAGIC   = 0x4C43;   /* "LC" */
constexpr uint8_t  SETTINGS_VERSION = 1;

struct SettingsData {
    uint16_t magic       = SETTINGS_MAGIC;
    uint8_t  version     = SETTINGS_VERSION;
    float    temperature = 0.8f;   /* 0 = siempre el token mas probable */
    float    topp        = 0.9f;   /* muestreo por nucleo               */
    uint16_t maxTokens   = 160;    /* tokens nuevos por respuesta       */
    bool     showStats   = true;   /* tok/s bajo cada respuesta         */
    bool     serialEcho  = true;   /* copia el chat de la pantalla por serie */
    bool     autoCap     = true;   /* mayuscula al empezar una frase    */
};

namespace limits {
constexpr float    kTempMin = 0.0f, kTempMax = 1.5f, kTempStep = 0.1f;
constexpr float    kToppMin = 0.5f, kToppMax = 1.0f, kToppStep = 0.05f;
constexpr uint16_t kTokMin = 16, kTokMax = 384, kTokStep = 16;
}  // namespace limits

/* Lleva cada campo a su rango (y corrige NaN). true si algo cambio. */
bool sanitize(SettingsData& s);
/* Suma `steps` pasos a un valor y lo deja en rango, redondeado al paso. */
float    stepTemperature(float v, int steps);
float    stepTopp(float v, int steps);
uint16_t stepMaxTokens(uint16_t v, int steps);

#endif  // STORAGE_SETTINGS_DATA_H
