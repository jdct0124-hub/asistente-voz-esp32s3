/*
 * test_comandos.cpp — El motor de ordenes (command_engine.cpp) en el PC.
 *
 * Se compila el command_engine.cpp de verdad contra test/host/shim (String de
 * Arduino) y un registro de equipos falso que hace lo mismo que devices.cpp
 * con el estado, sin GPIO. Cada fila: frase -> que equipo cambia y como.
 */
#include <cstdio>
#include <cstring>

#include "../../command_engine.h"
#include "../../devices.h"
#include "test_util.h"

HostSerial Serial;
uint32_t   millis() { return 1000; }

/* ── registro falso: el estado como en devices.cpp, sin hardware ── */
namespace {
Device  g_devs[MAX_DEVICES];
uint8_t g_n = 0;

Device& alta(const char* nombre, DevType t, uint8_t caps) {
    Device& d = g_devs[g_n];
    d = Device{};
    d.id = (uint8_t)(g_n + 1);
    strncpy(d.name, nombre, DEVICE_NAME_LEN - 1);
    d.type = t;
    d.caps = caps;
    d.brightness = 100;
    d.r = d.g = d.b = 255;
    d.speed = 100;
    g_n++;
    return d;
}

void casa() {
    g_n = 0;
    alta("Luz sala", DT_BULB, CAP_POWER | CAP_BRIGHTNESS);
    alta("Lampara", DT_STRIP, CAP_POWER | CAP_BRIGHTNESS | CAP_COLOR);
    alta("Cortina", DT_CURTAIN, CAP_POWER | CAP_POSITION);
    alta("Ventilador", DT_MOTOR, CAP_POWER | CAP_SPEED | CAP_DIRECTION);
    alta("Bombillo cuarto", DT_BULB, CAP_POWER);
}

Device& dev(const char* nombre) {
    for (uint8_t i = 0; i < g_n; i++)
        if (!strcmp(g_devs[i].name, nombre)) return g_devs[i];
    std::printf("  (no existe %s)\n", nombre);
    return g_devs[0];
}
}  // namespace

namespace Devices {
uint8_t count() { return g_n; }
Device* get(uint8_t i) { return i < g_n ? &g_devs[i] : nullptr; }
Device* byId(uint8_t id) {
    for (uint8_t i = 0; i < g_n; i++)
        if (g_devs[i].id == id) return &g_devs[i];
    return nullptr;
}
bool setPower(Device& d, bool on) {
    if (!(d.caps & CAP_POWER) && d.type != DT_CURTAIN) return false;
    if (d.type == DT_CURTAIN) return setPosition(d, on ? 100 : 0);
    d.on = on;
    return true;
}
bool setBrightness(Device& d, int pct) {
    if (!(d.caps & CAP_BRIGHTNESS)) return false;
    d.brightness = (uint8_t)constrain(pct, 0, 100);
    d.on = d.brightness > 0;
    return true;
}
bool setColor(Device& d, uint8_t r, uint8_t g, uint8_t b) {
    if (!(d.caps & CAP_COLOR)) return false;
    d.r = r; d.g = g; d.b = b; d.on = true;
    return true;
}
bool setPosition(Device& d, int pct) {
    if (!(d.caps & CAP_POSITION)) return false;
    d.position = (uint8_t)constrain(pct, 0, 100);
    d.on = d.position > 0;
    return true;
}
bool setSpeed(Device& d, int pct) {
    if (!(d.caps & CAP_SPEED)) return false;
    d.speed = (uint8_t)constrain(pct, 0, 100);
    d.on = d.speed > 0;
    return true;
}
bool setDirection(Device& d, bool dir) {
    if (!(d.caps & CAP_DIRECTION)) return false;
    d.dir = dir;
    return true;
}
bool stop(Device& d) {
    if (d.type == DT_CURTAIN) return true;
    return setPower(d, false);
}
}  // namespace Devices

namespace {

CmdResult di(const char* frase) { return CommandEngine::run(String(frase), "test"); }

void encendidoApagado() {
    std::printf("comandos: encender y apagar\n");
    casa();
    CHECK(di("enciende la luz de la sala").ok && dev("Luz sala").on);
    CHECK(di("apaga la luz de la sala").ok && !dev("Luz sala").on);
    CHECK(di("prende el bombillo del cuarto").ok && dev("Bombillo cuarto").on);
    CHECK(di("apágalo").entendido);                         /* pronombre pegado, sin equipo: no rompe */
    CHECK(di("Apaga el BOMBILLO cuarto").ok && !dev("Bombillo cuarto").on);   /* mayusculas */
    CHECK(di("enciéndeme la lámpara").ok && dev("Lampara").on);              /* tildes y pronombre */
    CHECK(di("mata la lampara").ok && !dev("Lampara").on);                   /* coloquial */
    CHECK(di("alumbra la sala").ok && dev("Luz sala").on);
}

void niveles() {
    std::printf("comandos: niveles\n");
    casa();
    CHECK(di("pon la luz de la sala al 30%").ok && dev("Luz sala").brightness == 30);
    CHECK(di("sube la luz de la sala").ok && dev("Luz sala").brightness == 50);   /* paso de 20 */
    CHECK(di("baja un poco la luz de la sala").ok && dev("Luz sala").brightness == 40);
    CHECK(di("luz de la sala a tope").ok && dev("Luz sala").brightness == 100);
    CHECK(di("pon la luz de la sala al setenta y cinco por ciento").ok && dev("Luz sala").brightness == 75);
    CHECK(di("ventilador al 40").ok && dev("Ventilador").speed == 40);
    CHECK(di("sube el ventilador al 80").ok && dev("Ventilador").speed == 80);   /* "sube al" = poner */
    CHECK(di("pon la luz de la sala a la mitad").ok && dev("Luz sala").brightness == 50);
    CHECK(!di("pon el bombillo del cuarto al 50").ok);     /* sin brillo: no puede */
}

void colores() {
    std::printf("comandos: colores\n");
    casa();
    CHECK(di("pon la lampara en azul").ok && dev("Lampara").b == 255 && dev("Lampara").r == 0);
    CHECK(di("lampara roja").ok && dev("Lampara").r == 255 && dev("Lampara").g == 0);
    CHECK(di("pon la lampara azul claro").ok && dev("Lampara").r == 100);   /* dos palabras antes que una */
    CHECK(di("lampara verde al 20%").ok && dev("Lampara").brightness == 20);
    CHECK(!di("pon la luz de la sala en verde").ok);       /* sin color */
}

void cortinaYMotor() {
    std::printf("comandos: cortina y motor\n");
    casa();
    CHECK(di("abre la cortina").ok && dev("Cortina").position == 100);
    CHECK(di("cierra la cortina").ok && dev("Cortina").position == 0);
    CHECK(di("abre la cortina al 30").ok && dev("Cortina").position == 30);
    CHECK(di("sube la persiana").ok && dev("Cortina").position == 100);    /* subir en cortina = abrir */
    CHECK(di("invierte el ventilador").ok && dev("Ventilador").dir);
    CHECK(di("para el ventilador").ok && !dev("Ventilador").on);
}

void variasYGrupos() {
    std::printf("comandos: varias ordenes y grupos\n");
    casa();
    CmdResult r = di("enciende la luz de la sala y apaga el ventilador");
    CHECK(r.ok && dev("Luz sala").on && !dev("Ventilador").on);
    r = di("enciende la lampara y ponla al 50");          /* la 2a hereda el equipo */
    CHECK(r.ok && dev("Lampara").brightness == 50);
    r = di("apaga la lampara y la luz de la sala");        /* la 2a hereda el verbo */
    CHECK(r.ok && !dev("Lampara").on && !dev("Luz sala").on);
    r = di("enciende la sala, apaga el cuarto");
    CHECK(r.ok && dev("Luz sala").on && !dev("Bombillo cuarto").on);
    r = di("enciende todas las luces");
    CHECK(r.ok && dev("Luz sala").on && dev("Lampara").on && dev("Bombillo cuarto").on && !dev("Ventilador").on);
    r = di("apaga todo");
    CHECK(r.ok && !dev("Luz sala").on && !dev("Lampara").on && !dev("Ventilador").on);
    r = di("pon la luz al setenta y cinco");               /* "y cinco" no parte la frase */
    CHECK(r.ok && dev("Luz sala").brightness == 75);       /* "luz" esta en el nombre "Luz sala" */
    r = di("enciende las luces y el ventilador");
    CHECK(r.ok && dev("Ventilador").on && dev("Cortina").position == 0);
}

void noEntiende() {
    std::printf("comandos: lo que no entiende\n");
    casa();
    CmdResult r = di("");
    CHECK(!r.ok && !r.entendido);
    r = di("hola que tal");
    CHECK(!r.ok && !r.entendido);
    r = di("enciende la nevera");                          /* no existe: no adivina */
    CHECK(!r.ok);
    r = di("enciende el foco");                            /* dos focos: pide el nombre */
    CHECK(!r.ok && r.entendido);
    r = di("pon la luz de la sala en verde");              /* la nombrada no tiene color: no pinta otra */
    CHECK(!r.ok && dev("Lampara").g == 255 && strstr(r.mensaje.c_str(), "Luz sala"));
    g_n = 0;
    r = di("enciende la luz de la sala");
    CHECK(!r.ok && strstr(r.mensaje.c_str(), "No hay dispositivos"));
}

}  // namespace

void testComandos() {
    encendidoApagado();
    niveles();
    colores();
    cortinaYMotor();
    variasYGrupos();
    noEntiende();
}
