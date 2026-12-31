// ============================================================================
//  config.h - Constantes de hardware y del sistema (v2)
// ----------------------------------------------------------------------------
//  Todo lo que dependa de TU placa esta aqui. Lo que configura el usuario
//  (WiFi, wit.ai, dispositivos) vive en la web, no en el codigo.
// ============================================================================
#pragma once
#include <Arduino.h>

#define FW_VERSION        "3.3.0"
#define FW_NAME           "Asistente de Voz Smart Home"

// --- Microfono INMP441 (I2S) -------------------------------------------------
#define I2S_BCLK          5
#define I2S_WS            6
#define I2S_DIN           4
#define I2S_PORT          I2S_NUM_0

// --- LED RGB de estado integrado (WS2812; 48 en la mayoria, 38 en algunas) --
#define RGB_LED_PIN       48

// --- Red ----------------------------------------------------------------------
#define AP_SSID           "Asistente-Voz"
#define HOSTNAME          "vozagente"      // http://vozagente.local
#define CONNECT_TIMEOUT_MS 15000
#define CONNECT_ATTEMPTS   3

// --- Audio / deteccion de voz (VAD adaptativo) ------------------------------
#define SAMPLE_RATE        16000
#define MIC_GAIN           4
#define VAD_MIN_THRESHOLD  400
#define VAD_FACTOR         5
#define VAD_SILENCE_FACTOR 2
#define VAD_BLOQUES_VOZ    3
#define PREROLL_MS         350
#define MAX_UTTERANCE_S    5.0f
#define MIN_UTTERANCE_MS   700
#define SILENCE_STOP_MS    700
#define MIN_VOZ_MS         250
#define LISTEN_TIMEOUT_MS  6000

// --- wit.ai -------------------------------------------------------------------
#define WIT_SPEECH_URL     "https://api.wit.ai/speech?v=20240401"
#define WIT_MESSAGE_URL    "https://api.wit.ai/message?v=20240401&q=hola"

// --- MQTT (opcional, Adafruit IO) ----------------------------------------------
#define AIO_SERVER         "io.adafruit.com"
#define AIO_SERVERPORT     1883

// --- Dispositivos ---------------------------------------------------------------
#define MAX_DEVICES        12
#define MAX_PINS_PER_DEV   4
#define DEVICE_NAME_LEN    24
#define DEVICES_FILE       "/devices.json"
#define SAVE_DEBOUNCE_MS   3000     // espera tras el ultimo cambio antes de escribir
#define PWM_FREQ_HZ        5000
#define PWM_RESOLUTION     8        // 0-255
#define LEDC_MAX_CHANNELS  8        // limite fisico del ESP32-S3

// --- Web ------------------------------------------------------------------------
#define HTTP_PORT          80
#define STATUS_HISTORY     8        // ultimos comandos que guarda para el panel
