// ============================================================================
//  wake.h - Palabra de activacion 100 % offline con ESP-SR (WakeNet)
// ----------------------------------------------------------------------------
//  Usa el motor AFE + WakeNet de Espressif, que corre nativo en el ESP32-S3.
//  Le damos el audio del microfono (16 kHz, mono, 16 bit) con feed() y una
//  tarea aparte llama a fetch(), que bloquea hasta procesar un bloque y avisa
//  cuando reconoce la palabra. No hay internet ni cuotas de por medio.
//
//  Limitacion: WakeNet solo reconoce palabras que Espressif entreno de
//  fabrica ("Alexa", "Hi ESP", "Jarvis"...). Una palabra propia como "casita"
//  no es posible offline; para eso esta el modo online (wit.ai).
//
//  Requiere: core esp32 >= 3.x, particion "model" con srmodels.bin.
// ============================================================================
#pragma once
#include <Arduino.h>

namespace Wake {
  bool begin(const char *preferido);        // carga el modelo; false si no hay
  bool ready();
  const char *word();                       // nombre legible: "Alexa"
  int  chunkSamples();                      // muestras que espera cada feed()

  // Sensibilidad: 0 = baja (umbral 0.80), 1 = la del modelo (~0.64), 2 = alta (0.55).
  // Con acento no ingles conviene 2; si se dispara sola, baja a 1 o 0.
  void setSensitivity(int nivel);
  int  sensitivity();
  const char *lastWord();                   // que palabra sono la ultima vez

  void feed(const int16_t *pcm, int n);     // n == chunkSamples()
  bool detected();                          // true UNA vez por deteccion
  void pause();                             // no procesar (mientras grabamos)
  void resume();
}
