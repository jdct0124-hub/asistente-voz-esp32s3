/*
 * ============================================================================
 *  Asistente de Voz Smart Home - ESP32-S3  (v3.2: v3 + pantalla tactil)
 * ----------------------------------------------------------------------------
 *  Voz -> wit.ai -> texto -> motor de comandos (reglas) -> dispositivo (GPIO/PWM)
 *  La v3 entera (voz con "Jarvis", wit.ai, dispositivos, web, MQTT) + una TFT
 *  ILI9341 tactil con Chat / Equipos / Estado / Ajustes, con la misma
 *  interfaz y conexiones que la v4, pero SIN modelo de lenguaje: cada orden
 *  la resuelve el command_engine de siempre.
 *
 *  Modulos de v3 (raiz):      settings, net, voice, wake, devices,
 *                             command_engine, api, web_ui.h
 *  Modulos de pantalla (src/): app (arranque y bucle), chat (historial),
 *                             ui + display (pantalla), storage (preferencias),
 *                             serial (consola)
 *
 *  Placa: ESP32S3 Dev Module, PSRAM OPI, Flash 16MB, USB CDC On Boot
 *  desactivado. partitions.csv (en esta carpeta) es el de v3.
 *  Librerias: ArduinoJson 7, Adafruit MQTT Library, Adafruit ILI9341 (+ GFX).
 *  Ver README.md.
 * ============================================================================
 */
#include "src/app/App.h"

void setup() { app::setup(); }

void loop() { app::loop(); }
