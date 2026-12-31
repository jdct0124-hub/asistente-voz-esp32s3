#include "Historial.h"

namespace historial {

bool registrar(Datos& d, uint8_t causa, bool mala) {
    d.arranques++;
    d.ultima = (uint8_t)(d.n == 0 ? 0 : (d.ultima + 1) % kCausas);
    d.causas[d.ultima] = causa;
    if (d.n < kCausas) d.n++;
    d.malosSeguidos = mala ? (uint8_t)(d.malosSeguidos < 255 ? d.malosSeguidos + 1 : 255) : 0;
    return d.malosSeguidos >= kMalosSeguidos;
}

void estable(Datos& d) { d.malosSeguidos = 0; }

uint8_t causa(const Datos& d, int i) {
    if (i < 0 || i >= d.n) return 0xFF;
    return d.causas[(d.ultima - i + kCausas) % kCausas];
}

bool sanear(Datos& d) {
    if (d.magic != Datos{}.magic || d.n > kCausas || d.ultima >= kCausas) {
        d = Datos{};
        return false;
    }
    return true;
}

}  // namespace historial
