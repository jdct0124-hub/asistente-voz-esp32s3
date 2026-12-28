/*
 * Clock.h — Reloj de pared por software (la placa no tiene RTC ni WiFi).
 * Empieza en 00:00 al arrancar; se pone en hora desde AJUSTES o con
 * "/hora HH:MM" por serie. No se guarda: tras un reinicio volveria a ser
 * una hora falsa.
 */
#ifndef APP_CLOCK_H
#define APP_CLOCK_H

#include <stdint.h>

namespace appClock {

uint16_t minuteOfDay();                 /* 0..1439 */
void     set(uint8_t hour, uint8_t minute);
void     addMinutes(int delta);         /* con vuelta en 24 h */
void     format(uint16_t minute, char* out);   /* "HH:MM", out >= 6 bytes */

}  // namespace appClock

#endif  // APP_CLOCK_H
