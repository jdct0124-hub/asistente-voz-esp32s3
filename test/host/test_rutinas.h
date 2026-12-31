/*
 * test_rutinas.h — Tests del modelo de rutinas (v3.4 / v4.2). Se incluye
 * desde test_main.cpp.
 */
#ifndef TEST_RUTINAS_H
#define TEST_RUTINAS_H

#include "../../src/rutinas/Rutina.h"

static void testRutinas() {
    std::printf("rutinas\n");
    using namespace rutinas;

    /* el resumen lleva comillas angulares: el chat (CP437) las tiene */
    CHECK_EQ((uint8_t)text::toGlyph(0x00AB), 0xAE);
    CHECK_EQ((uint8_t)text::toGlyph(0x00BB), 0xAF);

    /* dias: tm_wday 0 = domingo -> bit 6; 1 = lunes -> bit 0 */
    CHECK_EQ(bitDia(1), 0x01);
    CHECK_EQ(bitDia(0), 0x40);
    CHECK_EQ(bitDia(6), 0x20);

    Rutina r;
    snprintf(r.nombre, sizeof r.nombre, "%s", "Buenas noches");
    r.conHora = true;
    r.hora = 22;
    r.minuto = 30;
    r.dias = kLaborables;
    CHECK(!tocaAhora(r, 1, 22 * 60 + 30));           /* sin acciones: nada que hacer */
    CHECK(agregarAccion(r, "apaga todo"));
    CHECK(tocaAhora(r, 1, 22 * 60 + 30));            /* lunes 22:30 */
    CHECK(!tocaAhora(r, 1, 22 * 60 + 31));
    CHECK(!tocaAhora(r, 0, 22 * 60 + 30));            /* domingo: no es laborable */
    r.activa = false;
    CHECK(!tocaAhora(r, 1, 22 * 60 + 30));            /* desactivada */
    r.activa = true;
    r.conHora = false;
    CHECK(!tocaAhora(r, 1, 22 * 60 + 30));            /* sin hora: solo a mano */
    r.conHora = true;

    /* normalizar */
    char t[64];
    normaliza("  \xC2\xA1" "Buenas   NOCHES!  ", t, sizeof t);   /* ¡Buenas   NOCHES! */
    CHECK_STR(t, "buenas noches");
    normaliza("Ma\xC3\xB1" "ana en el Sal\xC3\xB3n", t, sizeof t);  /* Mañana en el Salón */
    CHECK_STR(t, "manana en el salon");
    normaliza("", t, sizeof t);
    CHECK_STR(t, "");

    /* por voz */
    CHECK(coincide(r, "buenas noches"));
    CHECK(coincide(r, "Buenas noches."));
    CHECK(coincide(r, "activa buenas noches"));
    CHECK(coincide(r, "activa la rutina buenas noches"));
    CHECK(coincide(r, "rutina Buenas Noches"));
    CHECK(!coincide(r, "apaga la luz de buenas noches"));
    CHECK(!coincide(r, "buenas"));
    CHECK(!coincide(r, ""));
    Rutina corta;
    snprintf(corta.nombre, sizeof corta.nombre, "%s", "ok");
    CHECK(!coincide(corta, "ok"));                     /* nombre demasiado corto */

    /* horario en texto */
    textoHorario(r, t, sizeof t);
    CHECK_STR(t, "22:30 \xC2\xB7 L M X J V");
    r.dias = kTodosLosDias;
    textoHorario(r, t, sizeof t);
    CHECK_STR(t, "Todos los d\xC3\xAD" "as \xC2\xB7 22:30");
    r.dias = 0x60;
    textoHorario(r, t, sizeof t);
    CHECK_STR(t, "22:30 \xC2\xB7 S D");
    r.conHora = false;
    textoHorario(r, t, sizeof t);
    CHECK_STR(t, "Solo a mano o por voz");

    /* acciones */
    Rutina a;
    CHECK(agregarAccion(a, "apaga todo"));
    CHECK(!agregarAccion(a, ""));
    for (int i = 1; i < kMaxAcciones; i++) CHECK(agregarAccion(a, "enciende la lampara"));
    CHECK(!agregarAccion(a, "una mas"));               /* llena */
    CHECK_EQ(a.n, kMaxAcciones);
    CHECK(quitarAccion(a, 0));
    CHECK_EQ(a.n, kMaxAcciones - 1);
    CHECK_STR(a.acciones[0], "enciende la lampara");
    CHECK(!quitarAccion(a, 40));
    char larga[200];
    memset(larga, 'x', sizeof larga - 1);
    larga[sizeof larga - 1] = '\0';
    Rutina b;
    CHECK(agregarAccion(b, larga));                    /* se recorta, terminada en '\0' */
    CHECK_EQ(strlen(b.acciones[0]), kAccion - 1);

    /* saneado de lo que venga del JSON */
    Rutina z;
    z.hora = 30;
    z.minuto = 77;
    z.dias = 0xFF;
    z.n = 99;
    CHECK(sanitize(z));
    CHECK(z.hora < 24 && z.minuto < 60 && z.dias <= kTodosLosDias && z.n <= kMaxAcciones);
    Rutina ok;
    CHECK(!sanitize(ok));
}

#endif  // TEST_RUTINAS_H
