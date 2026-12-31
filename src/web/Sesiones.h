/*
 * Sesiones.h — Quien puede usar la web: emparejamiento con PIN y sesiones.
 *
 *   1. La pantalla (QR y Ajustes) muestra un PIN de 6 cifras, nuevo en cada
 *      arranque.
 *   2. El navegador lo envia una vez (POST /api/auth) y recibe una cookie de
 *      sesion aleatoria (128 bits, HttpOnly, SameSite=Strict).
 *   3. Todo /api/... exige esa cookie. SameSite=Strict + Content-Type JSON
 *      cortan el CSRF: otra web no puede mandar ordenes con la cookie.
 *
 * Intentos fallidos: a partir de 5 seguidos, espera creciente (30 s, 60 s...
 * hasta 15 min); a los 10 el PIN cambia. Puro (sin Arduino): la aleatoriedad
 * entra por un puntero a funcion y la hora como argumento.
 */
#ifndef WEB_SESIONES_H
#define WEB_SESIONES_H

#include <stddef.h>
#include <stdint.h>

namespace sesiones {

constexpr int      kMax = 4;              /* navegadores emparejados a la vez */
constexpr size_t   kTokenHex = 32;        /* 128 bits en hexadecimal */
constexpr size_t   kPinLen = 6;
constexpr int      kFallosAntesDeEsperar = 5;
constexpr int      kFallosCambiaPin = 10;
constexpr uint32_t kEsperaBaseMs = 30000, kEsperaMaxMs = 15UL * 60 * 1000;
constexpr char     kCookie[] = "av_s";

/* Lo que se guarda en NVS (los tokens validos). */
struct Guardado {
    uint32_t magic = 0x53455331;   /* "SES1" */
    char     tokens[kMax][kTokenHex + 1] = {};
    uint8_t  siguiente = 0;        /* hueco que se reutiliza al llenarse */
};

enum class Intento : uint8_t { OK, MAL, ESPERA };

class Control {
public:
    using Aleatorio = uint32_t (*)();
    explicit Control(Aleatorio rnd) : rnd_(rnd) {}

    void        nuevoPin();
    const char* pin() const { return pin_; }

    /* Comprueba el PIN. Con OK escribe el token nuevo en `token` (>= kTokenHex+1). */
    Intento  probarPin(const char* pin, uint32_t ahoraMs, char* token);
    uint32_t esperaRestanteMs(uint32_t ahoraMs) const;

    /* Cabecera "Cookie" completa: "a=1; av_s=...; b=2". */
    bool valida(const char* cookieHeader) const;
    void cerrarTodas();
    int  activas() const;

    /* Para guardar y cargar de NVS. cargar() descarta lo que no sea valido. */
    const Guardado& guardado() const { return g_; }
    void            cargar(const Guardado& g);
    bool            cambioPendiente() const { return cambio_; }
    void            guardadoHecho() { cambio_ = false; }

private:
    void nuevoToken(char* out);

    Aleatorio rnd_;
    Guardado  g_;
    char      pin_[kPinLen + 1] = "";
    int       fallos_ = 0;
    uint32_t  esperaHasta_ = 0;
    bool      esperando_ = false;
    bool      cambio_ = false;
};

/* Valor de la cookie `nombre` en una cabecera Cookie. false si no esta o no cabe. */
bool extraerCookie(const char* header, const char* nombre, char* out, size_t cap);
/* Compara sin cortar en la primera diferencia (no revela por tiempo cuanto acerto). */
bool igualesSinAtajo(const char* a, const char* b);

}  // namespace sesiones

#endif  // WEB_SESIONES_H
