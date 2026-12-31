/*
 * PantallaConfig.h — Pines de la TFT y constantes de la pantalla y del LLM.
 * (Las del asistente de voz siguen en config.h.)
 *
 * Pantalla, tactil y CS de la microSD: los mismos que ld2450_radar_screen
 * (CONEXIONES_S3.md). No chocan con el microfono (4/5/6) ni con el LED (48);
 * gpio_map.h los marca como "pantalla" para que ningun dispositivo los use.
 */
#ifndef APP_PANTALLA_CONFIG_H
#define APP_PANTALLA_CONFIG_H

#include <stddef.h>
#include <stdint.h>

#include "Perfil.h"

#if !defined(ARDUINO_ESP32S3_DEV) && !defined(CONFIG_IDF_TARGET_ESP32S3) && !defined(HOST_TEST)
#error "Este firmware es para ESP32-S3 (placa: ESP32S3 Dev Module, PSRAM: OPI)"
#endif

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

constexpr uint8_t TFT_ROTATION = 1;
constexpr int16_t SCREEN_W     = 320;
constexpr int16_t SCREEN_H     = 240;

/* ── LLM ── */
#define LLM_PARTITION "llm"                  /* partitions.csv: los pesos int8 */
constexpr uint32_t LLM_TASK_STACK = 4096;    /* medido: usa ~1,1 KB de 8 KB */
constexpr uint8_t  LLM_TASK_PRIO  = 1;       /* por debajo de la palabra de activacion (5) */
constexpr uint8_t  LLM_TASK_CORE  = 0;
constexpr size_t   LLM_INTERNAL_MAX = 2048;  /* solo activaciones pequenas en RAM interna: el
                                                 TLS de wit.ai necesita >32 KB contiguos (medido) */
constexpr size_t   PROMPT_MAX_BYTES = 256;

/* ── UI ── */
constexpr uint32_t UI_MIN_FRAME_MS = 40;     /* tope 25 FPS al recomponer */

#define NVS_NAMESPACE        "pantalla"      /* preferencias y calibracion (v3 y v5) */
#define NVS_LEGACY_NS_V4     "jarvis"        /* donde guardaba la v4: se migra al arrancar */
#define NVS_LEGACY_TOUCH_NS  "ld2450hmi"     /* calibracion hecha con el firmware del radar */
#define NVS_LEGACY_TOUCH_NS2 "llmchat"       /* ... o con esp32s3_llm_chat */

#endif  // APP_PANTALLA_CONFIG_H
