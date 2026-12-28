/*
 * SerialConsole.h — Monitor serie (115200, fin de linea "Nueva linea").
 *
 * Cualquier linea es un mensaje del chat: aparece en la pantalla como tuyo
 * (marcado "PC") y la respuesta del modelo sale por la pantalla y por serie.
 * Las lineas que empiezan por '/' son ordenes (/ayuda para la lista).
 */
#ifndef SERIAL_CONSOLE_H
#define SERIAL_CONSOLE_H

namespace serialConsole {

void begin();
void poll();   /* llamar en cada vuelta de loop() */

}  // namespace serialConsole

#endif  // SERIAL_CONSOLE_H
