/*
 * Borrador.h — El equipo que se esta creando desde la pantalla (v3.5).
 *
 * "Nuevo equipo" va en tres pasos: tipo, nombre y pines. Aqui solo esta lo
 * que se puede probar sin la placa: que pin va a cada rol, sin repetirlos, y
 * que el nombre no choque con otro. La validacion de verdad (pin asignable,
 * en uso por otro equipo, canales PWM) la vuelve a hacer Devices::create, la
 * misma que usa la web.
 *
 * Puro (sin Arduino): se prueba en el PC.
 */
#ifndef EQUIPOS_BORRADOR_H
#define EQUIPOS_BORRADOR_H

#include <stddef.h>
#include <stdint.h>

namespace equipos {

constexpr int kMaxPins = 4;          /* MAX_PINS_PER_DEV */
constexpr int kNombre = 24;          /* DEVICE_NAME_LEN */

struct Borrador {
    uint8_t tipo = 0;                /* DevType */
    uint8_t nPins = 1;               /* pines que pide el tipo */
    char    nombre[kNombre] = "";
    int8_t  pins[kMaxPins] = {-1, -1, -1, -1};
    int8_t  rol = 0;                 /* el rol al que va el proximo pin */
    bool    invertir = false;        /* rele activo en bajo */
};

void empezar(Borrador& b, uint8_t tipo, uint8_t nPins);

/* indice del rol que tiene ese pin, o -1 */
int rolDe(const Borrador& b, int pin);

/* un pin ya elegido se quita (y ese rol queda para elegir); uno nuevo va al
   rol actual, que avanza al siguiente sin pin */
void tocarPin(Borrador& b, int pin);
void elegirRol(Borrador& b, int rol);
int  contarPins(const Borrador& b);
bool completo(const Borrador& b);

/* quita los espacios del principio y del final */
void recortar(char* s);

/* nombre no vacio y distinto de los existentes (sin mirar mayusculas ASCII,
   como Devices) */
bool nombreLibre(const char* nombre, const char* const* existentes, int n);

/* base, o "base 2", "base 3"... el primero libre */
void sugerirNombre(const char* base, const char* const* existentes, int n, char* out, size_t cap);

}  // namespace equipos

#endif  // EQUIPOS_BORRADOR_H
