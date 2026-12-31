// ============================================================================
//  gpio_map.h - Mapa de pines del ESP32-S3 (modulo con PSRAM octal, USB-UART)
// ----------------------------------------------------------------------------
//  No todos los GPIO del S3 sirven para cualquier cosa. Esta tabla es la que
//  usa la web para ofrecer solo pines seguros y explicar por que otros no.
//
//  Fuentes: ESP32-S3 datasheet / TRM, cap. "Strapping pins" y "SPI/PSRAM".
//   - 0        BOOT (strapping). Si esta en bajo al arrancar entra en modo flash.
//   - 3        strapping (JTAG select).
//   - 19, 20   USB D-/D+ nativo.
//   - 26..32   bus SPI del flash interno. Tocarlos cuelga la placa.
//   - 33..37   PSRAM octal (modulos N8R8 / OPI). Con PSRAM quad solo 35..37 son
//              los peligrosos, pero la placa de este proyecto es OPI.
//   - 43, 44   UART0 (TX/RX): es la consola por COM16.
//   - 45, 46   strapping (voltaje del flash / ROM log). 46 solo entrada.
//   - 4, 5, 6  microfono I2S de este proyecto.
//   - 9..16,21 pantalla ILI9341 + tactil XPT2046 + CS de la microSD (v4).
//   - 48       LED RGB de estado.
//   - 39..42   JTAG. Funcionan como GPIO normales si no se depura por JTAG.
//   - 1..20    tienen ADC; ADC2 (11..20) no se puede leer con WiFi activo,
//              pero como SALIDA (PWM/relay) funcionan sin problema.
// ============================================================================
#pragma once
#include <Arduino.h>
#include "config.h"

enum GpioClase : uint8_t {
  GPIO_OK        = 0,   // recomendado
  GPIO_CUIDADO   = 1,   // usable, con nota
  GPIO_SISTEMA   = 2,   // lo usa este firmware (mic, LED de estado)
  GPIO_RESERVADO = 3    // nunca
};

struct GpioInfo {
  uint8_t    pin;
  GpioClase  clase;
  const char *nota;
};

// Solo se listan los GPIO que existen fisicamente en el S3 (0..21, 26..48).
inline const GpioInfo GPIO_TABLA[] = {   // inline: una sola copia aunque lo incluyan varios .cpp
  { 0,  GPIO_RESERVADO, "BOOT (strapping)" },
  { 1,  GPIO_OK,        "ADC1" },
  { 2,  GPIO_OK,        "ADC1" },
  { 3,  GPIO_RESERVADO, "strapping JTAG" },
  { 4,  GPIO_SISTEMA,   "microfono I2S (SD)" },
  { 5,  GPIO_SISTEMA,   "microfono I2S (SCK)" },
  { 6,  GPIO_SISTEMA,   "microfono I2S (WS)" },
  { 7,  GPIO_OK,        "" },
  { 8,  GPIO_OK,        "" },
  { 9,  GPIO_SISTEMA,   "pantalla (RST)" },
  { 10, GPIO_SISTEMA,   "pantalla (CS)" },
  { 11, GPIO_SISTEMA,   "pantalla (MOSI)" },
  { 12, GPIO_SISTEMA,   "pantalla (SCK)" },
  { 13, GPIO_SISTEMA,   "pantalla (MISO)" },
  { 14, GPIO_SISTEMA,   "pantalla (DC)" },
  { 15, GPIO_SISTEMA,   "tactil (CS)" },
  { 16, GPIO_SISTEMA,   "tactil (IRQ)" },
  { 17, GPIO_OK,        "" },
  { 18, GPIO_OK,        "" },
  { 19, GPIO_RESERVADO, "USB D-" },
  { 20, GPIO_RESERVADO, "USB D+" },
  { 21, GPIO_SISTEMA,   "microSD (CS)" },
  { 26, GPIO_RESERVADO, "flash SPI" },
  { 27, GPIO_RESERVADO, "flash SPI" },
  { 28, GPIO_RESERVADO, "flash SPI" },
  { 29, GPIO_RESERVADO, "flash SPI" },
  { 30, GPIO_RESERVADO, "flash SPI" },
  { 31, GPIO_RESERVADO, "flash SPI" },
  { 32, GPIO_RESERVADO, "flash SPI" },
  { 33, GPIO_RESERVADO, "PSRAM octal" },
  { 34, GPIO_RESERVADO, "PSRAM octal" },
  { 35, GPIO_RESERVADO, "PSRAM" },
  { 36, GPIO_RESERVADO, "PSRAM" },
  { 37, GPIO_RESERVADO, "PSRAM" },
  { 38, GPIO_CUIDADO,   "en algunas placas es el LED RGB" },
  { 39, GPIO_CUIDADO,   "JTAG (ok si no depuras)" },
  { 40, GPIO_CUIDADO,   "JTAG (ok si no depuras)" },
  { 41, GPIO_CUIDADO,   "JTAG (ok si no depuras)" },
  { 42, GPIO_CUIDADO,   "JTAG (ok si no depuras)" },
  { 43, GPIO_RESERVADO, "UART0 TX (consola)" },
  { 44, GPIO_RESERVADO, "UART0 RX (consola)" },
  { 45, GPIO_RESERVADO, "strapping" },
  { 46, GPIO_RESERVADO, "strapping, solo entrada" },
  { 47, GPIO_OK,        "" },
  { 48, GPIO_SISTEMA,   "LED RGB de estado" },
};
inline constexpr size_t GPIO_TABLA_N = sizeof(GPIO_TABLA) / sizeof(GPIO_TABLA[0]);

inline const GpioInfo *gpioInfo(int pin) {
  for (size_t i = 0; i < GPIO_TABLA_N; i++)
    if (GPIO_TABLA[i].pin == pin) return &GPIO_TABLA[i];
  return nullptr;
}

// Un pin se puede asignar a un dispositivo solo si es OK o CUIDADO.
inline bool gpioAsignable(int pin) {
  const GpioInfo *g = gpioInfo(pin);
  return g && (g->clase == GPIO_OK || g->clase == GPIO_CUIDADO);
}
