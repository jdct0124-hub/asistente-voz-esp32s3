/*
 * ============================================================================
 *  Asistente de Voz Smart Home - ESP32-S3  (v4: pantalla tactil + Jarvis)
 * ----------------------------------------------------------------------------
 *  Voz -> wit.ai -> texto -> Jarvis (LLM en la placa) -> command_engine -> GPIO
 *  La v3 entera (voz, wit.ai, dispositivos, web, MQTT) + una TFT ILI9341
 *  tactil con Chat / Equipos / Estado / Ajustes, y un modelo de lenguaje de
 *  ~2 M de parametros entrenado para entender ordenes de domotica en espanol.
 *
 *  Modulos de v3 (raiz):      settings, net, voice, wake, devices,
 *                             command_engine, api, web_ui.h
 *  Modulos nuevos (src/):     app (arranque y bucle), llm (modelo int8),
 *                             chat (conversacion), ui + display (pantalla),
 *                             storage (preferencias), serial (consola)
 *
 *  Placa: ESP32S3 Dev Module, PSRAM OPI, Flash 16MB, USB CDC On Boot
 *  desactivado. partitions.csv (en esta carpeta) anade la particion "llm".
 *  Ver README.md.
 * ============================================================================
 */
#include "src/app/App.h"

void setup() { app::setup(); }

void loop() { app::loop(); }
