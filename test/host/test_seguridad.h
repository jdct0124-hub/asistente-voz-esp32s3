/*
 * test_seguridad.h — Sesiones de la web, historial de reinicios y cabecera
 * de los paquetes OTA (v5). Se incluye desde test_main.cpp.
 */
#pragma once

#include <cstring>

#include "../../src/app/Historial.h"
#include "../../src/ota/Paquete.h"
#include "../../src/web/Sesiones.h"
#include "test_util.h"

namespace {
uint32_t g_rnd = 12345;
uint32_t rndPrueba() { g_rnd = g_rnd * 1103515245u + 12345u; return g_rnd >> 3; }
}  // namespace

static void testSesiones() {
    std::printf("sesiones de la web\n");
    using namespace sesiones;
    Control c(rndPrueba);
    c.nuevoPin();
    CHECK_EQ(std::strlen(c.pin()), kPinLen);
    char tok[kTokenHex + 1] = "";
    CHECK(c.probarPin("000000", 0, tok) == Intento::MAL || std::strcmp(c.pin(), "000000") == 0);
    char pin[kPinLen + 1];
    std::memcpy(pin, c.pin(), sizeof pin);
    CHECK(c.probarPin(pin, 1000, tok) == Intento::OK);
    CHECK_EQ(std::strlen(tok), kTokenHex);
    CHECK(c.cambioPendiente());

    char cookie[96];
    std::snprintf(cookie, sizeof cookie, "tema=oscuro; %s=%s; otra=1", kCookie, tok);
    CHECK(c.valida(cookie));
    std::snprintf(cookie, sizeof cookie, "%s=%s", kCookie, tok);
    CHECK(c.valida(cookie));
    CHECK(!c.valida(""));
    CHECK(!c.valida(nullptr));
    CHECK(!c.valida("av_s=0123456789abcdef0123456789abcdef"));   /* token que nunca se dio */
    std::snprintf(cookie, sizeof cookie, "x%s=%s", kCookie, tok);      /* otro nombre que acaba igual */
    CHECK(!c.valida(cookie));
    tok[3] = tok[3] == 'a' ? 'b' : 'a';
    std::snprintf(cookie, sizeof cookie, "%s=%s", kCookie, tok);
    CHECK(!c.valida(cookie));

    /* guardar y cargar conserva las sesiones; basura no se carga */
    Guardado g = c.guardado();
    Control c2(rndPrueba);
    c2.cargar(g);
    CHECK_EQ(c2.activas(), 1);
    g.tokens[0][5] = 'Z';
    c2.cargar(g);
    CHECK_EQ(c2.activas(), 0);
    Guardado malo{};
    malo.magic = 7;
    c2.cargar(malo);
    CHECK_EQ(c2.activas(), 0);

    /* como mucho kMax: la quinta sustituye a la mas vieja */
    Control c3(rndPrueba);
    c3.nuevoPin();
    char toks[kMax + 1][kTokenHex + 1];
    for (int i = 0; i <= kMax; i++) {
        std::memcpy(pin, c3.pin(), sizeof pin);
        CHECK(c3.probarPin(pin, 0, toks[i]) == Intento::OK);
    }
    CHECK_EQ(c3.activas(), kMax);
    std::snprintf(cookie, sizeof cookie, "%s=%s", kCookie, toks[0]);
    CHECK(!c3.valida(cookie));
    std::snprintf(cookie, sizeof cookie, "%s=%s", kCookie, toks[kMax]);
    CHECK(c3.valida(cookie));
    c3.cerrarTodas();
    CHECK_EQ(c3.activas(), 0);
    CHECK(!c3.valida(cookie));

    /* intentos: 5 fallos -> espera; durante la espera ni el PIN bueno vale */
    Control c4(rndPrueba);
    c4.nuevoPin();
    std::memcpy(pin, c4.pin(), sizeof pin);
    char malo6[kPinLen + 1];
    std::memcpy(malo6, pin, sizeof malo6);
    malo6[0] = pin[0] == '9' ? '0' : (char)(pin[0] + 1);
    for (int i = 0; i < kFallosAntesDeEsperar; i++) CHECK(c4.probarPin(malo6, 100, tok) == Intento::MAL);
    CHECK(c4.esperaRestanteMs(100) == kEsperaBaseMs);
    CHECK(c4.probarPin(pin, 200, tok) == Intento::ESPERA);
    CHECK(c4.probarPin(pin, 100 + kEsperaBaseMs, tok) == Intento::OK);   /* pasada la espera, vale */
    CHECK(c4.probarPin("12345", 0x7FFFFFFF, tok) != Intento::OK);       /* longitud mala */
    CHECK(c4.probarPin(nullptr, 0x7FFFFFFF, tok) != Intento::OK);

    /* a los 10 fallos el PIN cambia: el viejo ya no sirve */
    Control c5(rndPrueba);
    c5.nuevoPin();
    std::memcpy(pin, c5.pin(), sizeof pin);
    std::memcpy(malo6, pin, sizeof malo6);
    malo6[0] = pin[0] == '9' ? '0' : (char)(pin[0] + 1);
    uint32_t t = 0;
    for (int i = 0; i < kFallosCambiaPin; i++) {
        t += kEsperaMaxMs + 1;
        c5.probarPin(malo6, t, tok);
    }
    CHECK(std::strcmp(c5.pin(), pin) != 0 || std::strcmp(c5.pin(), malo6) != 0);
    CHECK(c5.esperaRestanteMs(t) > 0);
    /* la espera no pasa de kEsperaMaxMs y es segura al desbordar millis() */
    Control c6(rndPrueba);
    c6.nuevoPin();
    const uint32_t casiFin = 0xFFFFFFF0u;
    for (int i = 0; i < 30; i++) c6.probarPin(malo6, casiFin, tok);
    CHECK(c6.esperaRestanteMs(casiFin) <= kEsperaMaxMs);
    CHECK(c6.esperaRestanteMs(casiFin + 20) > 0);   /* millis() ya dio la vuelta */

    char v[8];
    CHECK(extraerCookie("a=1; b=22", "b", v, sizeof v) && !std::strcmp(v, "22"));
    CHECK(!extraerCookie("a=1; b=123456789", "b", v, sizeof v));   /* no cabe */
    CHECK(!extraerCookie("ab=1", "a", v, sizeof v));
    CHECK(igualesSinAtajo("abc", "abc") && !igualesSinAtajo("abc", "abd") && !igualesSinAtajo("abc", "ab"));
}

static void testHistorial() {
    std::printf("historial de reinicios\n");
    using namespace historial;
    Datos d;
    CHECK(!registrar(d, 1, false));   /* encendido */
    CHECK(!registrar(d, 4, true));    /* panic */
    CHECK(!registrar(d, 4, true));
    CHECK(registrar(d, 6, true));     /* tercer reinicio malo seguido: modo seguro */
    CHECK_EQ(causa(d, 0), 6);
    CHECK_EQ(causa(d, 3), 1);
    CHECK_EQ(causa(d, 4), 0xFF);
    estable(d);
    CHECK(!registrar(d, 4, true));    /* tras funcionar 2 min se empieza de cero */
    CHECK(!registrar(d, 3, false));   /* reinicio por software: corta la racha */
    for (int i = 0; i < 20; i++) registrar(d, (uint8_t)(10 + i), false);
    CHECK_EQ(d.n, kCausas);
    CHECK_EQ(causa(d, 0), 29);
    CHECK_EQ(causa(d, kCausas - 1), 22);
    CHECK_EQ(d.arranques, 26u);
    Datos roto;
    roto.n = 99;
    CHECK(!sanear(roto));
    CHECK_EQ(roto.n, 0);
    CHECK(sanear(d));
}

static void testPaqueteOta() {
    std::printf("paquetes OTA\n");
    using namespace ota;
    uint8_t h[kCabecera] = {'A', 'V', 'O', 'T', 'A', '1', 0, 0};
    const uint32_t bytes = 1500000;
    std::memcpy(h + 8, &bytes, 4);
    const uint32_t perfil = 0;
    std::memcpy(h + 12, &perfil, 4);
    std::memcpy(h + 16, "5.0.1", 6);
    h[32] = 0xAB;
    Cabecera c;
    CHECK(leerCabecera(h, sizeof h, 0, c) == Error::NINGUNO);
    CHECK_EQ(c.bytes, bytes);
    CHECK(!std::strcmp(c.version, "5.0.1"));
    CHECK_EQ(c.firma[0], 0xAB);
    CHECK(leerCabecera(h, sizeof h, 1, c) == Error::PERFIL);
    CHECK(leerCabecera(h, kCabecera - 1, 0, c) == Error::MAGIC);
    uint8_t g[kCabecera];
    std::memcpy(g, h, sizeof g);
    g[5] = '2';
    CHECK(leerCabecera(g, sizeof g, 0, c) == Error::MAGIC);
    std::memcpy(g, h, sizeof g);
    const uint32_t enorme = kMaxFirmware + 1;
    std::memcpy(g + 8, &enorme, 4);
    CHECK(leerCabecera(g, sizeof g, 0, c) == Error::TAMANO);
    std::memcpy(g, h, sizeof g);
    std::memcpy(g + 16, "5.0;rm", 7);
    CHECK(leerCabecera(g, sizeof g, 0, c) == Error::VERSION);
    std::memcpy(g, h, sizeof g);
    std::memset(g + 16, '9', 16);   /* sin \0: se corta, no se lee de mas */
    CHECK(leerCabecera(g, sizeof g, 0, c) == Error::NINGUNO);
    CHECK_EQ(std::strlen(c.version), 15u);

    CHECK(compararVersion("5.0.10", "5.0.9") > 0);
    CHECK(compararVersion("5.0", "5.0.0") == 0);
    CHECK(compararVersion("4.9.9", "5.0.0") < 0);
    CHECK(compararVersion("abc", "abd") == 0);   /* no cuelga con basura */
    CHECK(comprobarVersion("5.0.0", "5.0.0", false) == Error::ANTIGUA);
    CHECK(comprobarVersion("4.3.0", "5.0.0", true) == Error::NINGUNO);
    CHECK(comprobarVersion("5.1.0", "5.0.0", false) == Error::NINGUNO);

    /* firma cruda -> DER: r con el bit alto (lleva 0x00), s con ceros delante */
    uint8_t crudo[kFirma] = {};
    crudo[0] = 0x80;
    crudo[31] = 0x01;
    crudo[32 + 2] = 0x7F;
    crudo[63] = 0x02;
    uint8_t der[kFirmaDerMax];
    const size_t n = firmaDer(crudo, der);
    CHECK_EQ(der[0], 0x30);
    CHECK_EQ(der[2], 0x02);
    CHECK_EQ(der[3], 33);       /* 0x00 + 32 bytes */
    CHECK_EQ(der[4], 0x00);
    CHECK_EQ(der[5], 0x80);
    CHECK_EQ(der[2 + 2 + 33], 0x02);
    CHECK_EQ(der[2 + 2 + 33 + 1], 30);   /* s sin sus dos ceros de delante */
    CHECK_EQ(der[2 + 2 + 33 + 2], 0x7F);
    CHECK_EQ(n, (size_t)(2 + 35 + 32));
    CHECK_EQ(der[1], n - 2);
    uint8_t ceros[kFirma] = {};
    CHECK_EQ(firmaDer(ceros, der), (size_t)(2 + 3 + 3));   /* el 0 ocupa un byte */
}
