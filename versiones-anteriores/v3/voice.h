// ============================================================================
//  voice.h - Microfono I2S + VAD + wit.ai, en su propia tarea FreeRTOS
// ----------------------------------------------------------------------------
//  La v1 hacia todo en loop(): mientras grababa o subia audio, la web no
//  respondia. Aqui la captura y la transcripcion corren en una tarea en el
//  core 0; el texto resultante se entrega al loop principal por una cola y
//  ahi lo ejecuta el motor de comandos. La tarea nunca toca los dispositivos.
// ============================================================================
#pragma once
#include <Arduino.h>

enum VoiceState : uint8_t {
  VS_OFF = 0,      // sin WiFi / sin token: no escucha
  VS_IDLE,         // esperando voz
  VS_RECORDING,    // grabando la frase
  VS_LISTENING,    // oyo la wake word sola, espera la orden
  VS_THINKING,     // subiendo a wit.ai
  VS_EXECUTING,    // el loop principal esta ejecutando el comando
  VS_OK,           // comando ejecutado
  VS_ERROR         // no se entendio / fallo
};

namespace Voice {
  bool begin();                              // I2S + tarea
  void setEnabled(bool en);                  // false mientras no hay red/token

  VoiceState  state();
  const char *stateName();

  const char *offlineWakeWord();             // "Alexa" (modelo cargado) o "" si no hay
  void        setWakeSensitivity(int nivel); // 0 baja, 1 normal, 2 alta
  bool        offlineReady();
  void listenNow();                          // boton de la web: escucha sin wake word
  void recordSample();                       // grabacion manual de 5 s para /audio.wav
  void requestMicTest();                     // vumetro por el serie (15 s)
  void recalibrate();

  // Loop principal: recoge texto listo para ejecutar y devuelve el resultado
  // (para que el LED muestre OK/ERROR).
  bool popText(String &texto, bool &manual);
  void setResult(bool ok);

  // Diagnostico para la web.
  uint32_t nivel(); uint32_t umbral(); uint32_t ruido(); int32_t pico();
  String   lastHeard();                      // ultima transcripcion cruda
  uint32_t lastCycleMs();
  const uint8_t *audio(size_t &bytes);       // ultima grabacion PCM 16 bit
}
