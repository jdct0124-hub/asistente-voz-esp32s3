/*
 * Config.h — Pines y constantes del firmware (unica fuente de verdad).
 *
 * Pantalla, tactil y CS de la microSD: los mismos que ld2450_radar_screen
 * (CONEXIONES_S3.md), probados en este mismo modulo ILI9341 + XPT2046.
 *
 * GPIO prohibidos en el S3 N16R8 (no usar): 26-32 flash, 33-37 PSRAM octal,
 * 19/20 USB, 43/44 consola, 0/3/45/46 strapping.
 */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

#include <stddef.h>
#include <stdint.h>

#if !defined(ARDUINO_ESP32S3_DEV) && !defined(CONFIG_IDF_TARGET_ESP32S3) && !defined(HOST_TEST)
#error "Este firmware es para ESP32-S3 (placa: ESP32S3 Dev Module, PSRAM: OPI)"
#endif

#define FW_NAME    "LLM Chat S3"
#define FW_VERSION "1.0.0"

/* ── Bus SPI compartido (TFT + tactil + microSD) ── */
constexpr int8_t PIN_SPI_SCK   = 12;
constexpr int8_t PIN_SPI_MOSI  = 11;
constexpr int8_t PIN_SPI_MISO  = 13;
constexpr int8_t PIN_TFT_CS    = 10;
constexpr int8_t PIN_TFT_DC    = 14;
constexpr int8_t PIN_TFT_RST   = 9;
constexpr int8_t PIN_TOUCH_CS  = 15;
constexpr int8_t PIN_TOUCH_IRQ = 16;   /* cableado pero NO se lee (ver Touch.cpp) */
constexpr int8_t PIN_SD_CS     = 21;   /* sin uso: en alto para no ensuciar MISO  */

constexpr uint32_t TFT_SPI_HZ   = 40000000;
constexpr uint32_t TOUCH_SPI_HZ = 2000000;

/* ── Pantalla (rotacion 1: apaisado, como el proyecto del radar) ── */
constexpr uint8_t TFT_ROTATION = 1;
constexpr int16_t SCREEN_W     = 320;
constexpr int16_t SCREEN_H     = 240;

/* ── LLM ── */
constexpr uint32_t LLM_TASK_STACK = 8192;
constexpr uint8_t  LLM_TASK_PRIO  = 2;   /* por encima de loopTask (UI, prio 1) */
constexpr uint8_t  LLM_TASK_CORE  = 0;   /* sin WiFi: el core 0 esta libre       */
constexpr size_t   LLM_INTERNAL_MAX = 16384;   /* buffers <= esto van a RAM interna */
constexpr size_t   PROMPT_MAX_BYTES = 256;

/* ── UI ── */
constexpr uint32_t UI_MIN_FRAME_MS = 40;   /* tope 25 FPS al recomponer */

#define NVS_NAMESPACE        "llmchat"
#define NVS_LEGACY_TOUCH_NS  "ld2450hmi"   /* calibracion hecha con el firmware del radar */

#endif  // APP_CONFIG_H
