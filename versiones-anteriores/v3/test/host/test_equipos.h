/*
 * test_equipos.h — Tests del borrador de "Nuevo equipo" (v3.5 / v4.3). Se
 * incluye desde test_main.cpp.
 */
#ifndef TEST_EQUIPOS_H
#define TEST_EQUIPOS_H

#include "../../src/equipos/Borrador.h"

static void testEquipos() {
    std::printf("equipos\n");
    using namespace equipos;

    /* un LED RGB: 3 pines, se rellenan en orden */
    Borrador b;
    empezar(b, 2, 3);
    CHECK_EQ(b.tipo, 2);
    CHECK_EQ(b.rol, 0);
    CHECK(!completo(b));
    CHECK(!b.invertir);
    tocarPin(b, 17);
    CHECK_EQ(b.pins[0], 17);
    CHECK_EQ(b.rol, 1);
    tocarPin(b, 18);
    tocarPin(b, 47);
    CHECK(completo(b));
    CHECK_EQ(b.pins[2], 47);
    CHECK_EQ(rolDe(b, 18), 1);
    CHECK_EQ(rolDe(b, 7), -1);

    /* tocar un pin ya elegido lo quita y deja ese rol para elegir otro */
    tocarPin(b, 18);
    CHECK_EQ(b.pins[1], -1);
    CHECK_EQ(b.rol, 1);
    CHECK(!completo(b));
    tocarPin(b, 8);
    CHECK_EQ(b.pins[1], 8);
    CHECK(completo(b));

    /* completo: tocar otro pin cambia el del rol elegido, sin repetir */
    elegirRol(b, 0);
    CHECK_EQ(b.rol, 0);
    tocarPin(b, 1);
    CHECK_EQ(b.pins[0], 1);
    CHECK_EQ(rolDe(b, 17), -1);
    tocarPin(b, 47);                   /* 47 ya es del azul: se quita de ahi */
    CHECK_EQ(b.pins[2], -1);
    CHECK_EQ(b.rol, 2);

    /* roles fuera de rango no se eligen; los pines no se guardan mas alla de nPins */
    elegirRol(b, 3);
    CHECK_EQ(b.rol, 2);
    elegirRol(b, -1);
    CHECK_EQ(b.rol, 2);
    Borrador uno;
    empezar(uno, 0, 1);
    tocarPin(uno, 7);
    CHECK(completo(uno));
    CHECK_EQ(uno.rol, 0);              /* un solo pin: se queda en el */
    tocarPin(uno, 8);                  /* cambia el pin, no se sale del array */
    CHECK_EQ(uno.pins[0], 8);
    CHECK_EQ(uno.pins[1], -1);
    CHECK_EQ(contarPins(uno), 1);

    /* nPins se limita a kMaxPins */
    Borrador raro;
    empezar(raro, 6, 9);
    CHECK_EQ(raro.nPins, kMaxPins);

    /* nombres: sin espacios al borde, unicos sin distinguir mayusculas */
    const char* hay[] = {"Lampara", "LED RGB", "LED RGB 2"};
    CHECK(!nombreLibre("lampara", hay, 3));
    CHECK(!nombreLibre("  LAMPARA ", hay, 3));
    CHECK(nombreLibre("Ventilador", hay, 3));
    CHECK(!nombreLibre("   ", hay, 3));
    char n[24];
    sugerirNombre("Ventilador", hay, 3, n, sizeof n);
    CHECK_STR(n, "Ventilador");
    sugerirNombre("LED RGB", hay, 3, n, sizeof n);
    CHECK_STR(n, "LED RGB 3");
    sugerirNombre("Lampara", hay, 3, n, sizeof n);
    CHECK_STR(n, "Lampara 2");

    char t[24] = "  Luz sala  ";
    recortar(t);
    CHECK_STR(t, "Luz sala");
    char v[4] = "   ";
    recortar(v);
    CHECK_STR(v, "");
}

#endif  // TEST_EQUIPOS_H
