/*
 * Clock.h — Hora de los mensajes.
 * Con WiFi la da NTP (setTimezone() con la zona de AJUSTES). Sin WiFi hay un
 * reloj manual que empieza en 00:00 y se pone en hora con "/hora HH:MM".
 */
#ifndef APP_CLOCK_H
#define APP_CLOCK_H

#include <stdint.h>
#include <time.h>

namespace appClock {

void     setTimezone(int8_t horas);     /* UTC+horas; arranca NTP */
bool     synced();                      /* ya hay hora de NTP */
bool     localTime(struct tm& t);       /* fecha y hora locales; false sin NTP (v3.4) */
uint16_t minuteOfDay();                 /* 0..1439 */
void     set(uint8_t hour, uint8_t minute);
void     addMinutes(int delta);         /* con vuelta en 24 h */
void     format(uint16_t minute, char* out);   /* "HH:MM", out >= 6 bytes */

}  // namespace appClock

#endif  // APP_CLOCK_H
