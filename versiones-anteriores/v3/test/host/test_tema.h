/*
 * test_tema.h — Tests de los temas (v3.4 / v4.2): modo claro / oscuro /
 * automatico y color principal. Se incluye desde test_main.cpp.
 */
#ifndef TEST_TEMA_H
#define TEST_TEMA_H

#include "../../src/display/Theme.h"

static int lumaDe(uint16_t c) {
    const int r = (c >> 11) * 255 / 31, g = ((c >> 5) & 63) * 255 / 63, b = (c & 31) * 255 / 31;
    return (54 * r + 183 * g + 19 * b) >> 8;
}

static void testTema() {
    std::printf("tema\n");
    /* saneado */
    theme::Apariencia a;
    CHECK(!theme::sanitize(a));
    CHECK(a.modo == theme::Modo::CLARO);
    CHECK_EQ(a.acento, 0);
    a.modo = (theme::Modo)9;
    a.acento = 77;
    CHECK(theme::sanitize(a));
    CHECK(a.modo == theme::Modo::CLARO);
    CHECK_EQ(a.acento, 0);

    /* automatico: oscuro de 19:00 a 07:00 */
    CHECK(theme::esOscuro(theme::Modo::AUTO, 20 * 60));
    CHECK(theme::esOscuro(theme::Modo::AUTO, 6 * 60 + 59));
    CHECK(!theme::esOscuro(theme::Modo::AUTO, 7 * 60));
    CHECK(!theme::esOscuro(theme::Modo::AUTO, 12 * 60));
    CHECK(theme::esOscuro(theme::Modo::AUTO, 19 * 60));
    CHECK(theme::esOscuro(theme::Modo::OSCURO, 12 * 60));
    CHECK(!theme::esOscuro(theme::Modo::CLARO, 23 * 60));

    /* claro + verde = la paleta de siempre */
    theme::aplicar(false, 0);
    CHECK_EQ(theme::SEND, rgb565(0x00, 0xA8, 0x84));
    CHECK_EQ(theme::HEADER, rgb565(0x00, 0x80, 0x69));
    CHECK_EQ(theme::PAGE, rgb565(0xFF, 0xFF, 0xFF));
    CHECK_EQ(theme::TEXT, rgb565(0x11, 0x1B, 0x21));
    CHECK(!theme::oscuro());

    /* oscuro: fondo oscuro y letra clara */
    theme::aplicar(true, 0);
    CHECK(theme::oscuro());
    CHECK(lumaDe(theme::PAGE) < 50);
    CHECK(lumaDe(theme::CHAT_BG) < 50);
    CHECK(lumaDe(theme::TEXT) > 200);
    CHECK(lumaDe(theme::KEY_TEXT) - lumaDe(theme::KEY) > 100);
    CHECK_EQ(theme::QR_DARK, rgb565(0, 0, 0));      /* el QR siempre negro sobre blanco */
    CHECK_EQ(theme::QR_LIGHT, rgb565(255, 255, 255));

    /* cada color principal es distinto y la cabecera se lee en los dos modos */
    for (int oscuro = 0; oscuro < 2; oscuro++) {
        uint16_t vistos[theme::kAcentos];
        for (int i = 0; i < theme::kAcentos; i++) {
            theme::aplicar(oscuro != 0, (uint8_t)i);
            vistos[i] = theme::SEND;
            for (int j = 0; j < i; j++) CHECK(vistos[j] != theme::SEND);
            CHECK(lumaDe(theme::HEADER_TEXT) - lumaDe(theme::HEADER) > 90);
            CHECK(lumaDe(theme::HEADER_TEXT) - lumaDe(theme::SEND) > 40);   /* iconos blancos sobre el acento */
            CHECK(theme::nombreAcento((uint8_t)i)[0] != '\0');
        }
    }
    /* reposo: nunca / 30 s / 1 / 2 / 5 / 10 min; por defecto 2 min */
    theme::Apariencia r;
    CHECK_EQ(theme::segundosReposo(r.reposo), 120);
    CHECK_EQ(theme::segundosReposo(0), 0);
    CHECK_EQ(theme::segundosReposo(1), 30);
    CHECK_EQ(theme::segundosReposo(theme::kReposos - 1), 600);
    CHECK_EQ(theme::segundosReposo(200), 0);         /* fuera de rango: nunca */
    CHECK(theme::nombreReposo(0)[0] != 0);
    r.reposo = 50;
    CHECK(theme::sanitize(r));
    CHECK_EQ(r.reposo, 3);

    theme::aplicar(false, 200);                     /* fuera de rango: no se sale de la tabla */
    CHECK_EQ(theme::SEND, rgb565(0x00, 0xA8, 0x84));
    theme::aplicar(false, 0);
}

#endif  // TEST_TEMA_H
