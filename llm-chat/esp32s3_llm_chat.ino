/*
 * esp32s3_llm_chat — Un LLM (Llama-2 de 260 mil parametros) corriendo DENTRO
 * del ESP32-S3, con un chat tipo WhatsApp en la TFT ILI9341 tactil.
 *
 * Placa: ESP32S3 Dev Module, PSRAM: OPI PSRAM, Flash 16MB,
 *        Partition Scheme: 16M Flash (3MB APP/9.9MB FATFS).
 * Pantalla y tactil: mismas conexiones que ld2450_radar_screen (README.md).
 * Monitor serie a 115200 con "Nueva linea": lo que escribas aparece en el chat.
 */
#include "src/app/App.h"

void setup() { app::setup(); }

void loop() { app::loop(); }
