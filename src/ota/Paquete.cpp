#include "Paquete.h"

#include <stdlib.h>
#include <string.h>

namespace ota {

namespace {

constexpr char kMagic[8] = {'A', 'V', 'O', 'T', 'A', '1', 0, 0};

uint32_t u32(const uint8_t* p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

bool versionValida(const char* v) {
    if (!v[0]) return false;
    for (const char* p = v; *p; p++)
        if (!((*p >= '0' && *p <= '9') || *p == '.')) return false;
    return true;
}

}  // namespace

Error leerCabecera(const uint8_t* buf, size_t n, uint32_t perfilPlaca, Cabecera& out) {
    if (!buf || n < kCabecera || memcmp(buf, kMagic, sizeof kMagic) != 0) return Error::MAGIC;
    Cabecera c;
    c.bytes = u32(buf + 8);
    c.perfil = u32(buf + 12);
    memcpy(c.version, buf + 16, sizeof c.version);
    c.version[sizeof c.version - 1] = '\0';
    memcpy(c.firma, buf + 32, kFirma);
    if (c.bytes < 1024 || c.bytes > kMaxFirmware) return Error::TAMANO;
    if (!versionValida(c.version)) return Error::VERSION;
    if (c.perfil != perfilPlaca) return Error::PERFIL;
    out = c;
    return Error::NINGUNO;
}

int compararVersion(const char* a, const char* b) {
    while (*a || *b) {
        char* fa;
        char* fb;
        const long x = strtol(a, &fa, 10), y = strtol(b, &fb, 10);
        if (x != y) return x < y ? -1 : 1;
        if (fa == a && fb == b) break;   /* ni un numero mas en ninguna: no hay mas que comparar */
        a = *fa == '.' ? fa + 1 : fa;
        b = *fb == '.' ? fb + 1 : fb;
    }
    return 0;
}

Error comprobarVersion(const char* nueva, const char* actual, bool forzar) {
    if (!forzar && compararVersion(nueva, actual) <= 0) return Error::ANTIGUA;
    return Error::NINGUNO;
}

namespace {
/* Un INTEGER de 32 bytes sin signo: sin ceros a la izquierda, y con un 0x00
 * delante si el primer bit esta a 1 (si no, seria negativo). */
size_t entero(const uint8_t* v, uint8_t* out) {
    size_t i = 0;
    while (i < 31 && v[i] == 0) i++;
    const bool pad = v[i] & 0x80;
    const size_t n = 32 - i + (pad ? 1 : 0);
    out[0] = 0x02;
    out[1] = (uint8_t)n;
    size_t k = 2;
    if (pad) out[k++] = 0;
    memcpy(out + k, v + i, 32 - i);
    return 2 + n;
}
}  // namespace

size_t firmaDer(const uint8_t crudo[kFirma], uint8_t out[kFirmaDerMax]) {
    uint8_t r[35], s[35];
    const size_t lr = entero(crudo, r), ls = entero(crudo + 32, s);
    out[0] = 0x30;
    out[1] = (uint8_t)(lr + ls);
    memcpy(out + 2, r, lr);
    memcpy(out + 2 + lr, s, ls);
    return 2 + lr + ls;
}

const char* textoError(Error e) {
    switch (e) {
        case Error::NINGUNO: return "ok";
        case Error::MAGIC: return "no es un paquete .avota";
        case Error::TAMANO: return "tamano de firmware no valido";
        case Error::VERSION: return "version no valida";
        case Error::PERFIL: return "es para el otro perfil (con/sin LLM)";
        case Error::ANTIGUA: return "la version no es mas nueva que la instalada";
    }
    return "?";
}

}  // namespace ota
