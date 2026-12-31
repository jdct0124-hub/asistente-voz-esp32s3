/*
 * Rutina.h — Una rutina: nombre, horario opcional y una lista de ordenes.
 *
 * Las acciones son frases como las que se dicen por voz ("apaga todo",
 * "pon la lampara en azul"): las ejecuta command_engine, asi una rutina vale
 * para cualquier dispositivo sin codigo nuevo. Se lanzan a su hora, con un
 * toque (Equipos, Ajustes > Rutinas) o diciendo su nombre ("buenas noches",
 * "activa la rutina buenas noches").
 *
 * Puro (sin Arduino): se prueba en el PC. Guardado y ejecucion en Rutinas.
 */
#ifndef RUTINAS_RUTINA_H
#define RUTINAS_RUTINA_H

#include <stddef.h>
#include <stdint.h>

namespace rutinas {

constexpr int kMax = 8;              /* rutinas guardadas */
constexpr int kMaxAcciones = 6;      /* ordenes por rutina */
constexpr int kNombre = 28;          /* bytes, UTF-8 */
constexpr int kAccion = 56;

constexpr uint8_t kTodosLosDias = 0x7F;   /* bit 0 = lunes ... bit 6 = domingo */
constexpr uint8_t kLaborables = 0x1F;

struct Rutina {
    char    nombre[kNombre] = "";
    bool    activa = true;
    bool    conHora = false;         /* false: solo a mano o por voz */
    uint8_t hora = 7, minuto = 0;
    uint8_t dias = kTodosLosDias;
    uint8_t n = 0;                   /* acciones usadas */
    char    acciones[kMaxAcciones][kAccion] = {};
};

/* Bit del dia para tm_wday (0 = domingo). */
uint8_t bitDia(int tmWday);
/* Le toca ejecutarse en ese dia (tm_wday) y minuto del dia. */
bool tocaAhora(const Rutina& r, int tmWday, uint16_t minutoDelDia);

/* Minusculas, sin tildes ni signos, espacios simples: para comparar frases. */
void normaliza(const char* utf8, char* out, size_t cap);
/* La frase pide esta rutina: es su nombre, o "activa / ejecuta / rutina / modo
 * / activa la rutina ..." + su nombre. Nombres de menos de 3 letras, nunca. */
bool coincide(const Rutina& r, const char* frase);

/* "07:00 · L M X J V", "Todos los d\xC3\xAD" "as 22:30", "Solo a mano o por voz". */
void textoHorario(const Rutina& r, char* out, size_t cap);

bool agregarAccion(Rutina& r, const char* orden);   /* false si no cabe o esta vacia */
bool quitarAccion(Rutina& r, int i);
/* Deja horas, dias y n en rango y los textos terminados en '\0'. true si cambio algo. */
bool sanitize(Rutina& r);

}  // namespace rutinas

#endif  // RUTINAS_RUTINA_H
