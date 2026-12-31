/*
 * EquipoVista.h — Como se ve y se toca un equipo en la pantalla: lo comparten
 * la lista (DevicesScreen) y el detalle (DeviceScreen). Solo lectura del
 * estado y llamadas a Devices::set*, que avisan a MQTT por su cuenta.
 */
#ifndef UI_EQUIPO_VISTA_H
#define UI_EQUIPO_VISTA_H

#include <stdio.h>

#include "../../devices.h"
#include "../display/Frame.h"

namespace vista {

inline bool encendido(const Device& d) { return d.type == DT_CURTAIN ? d.position > 0 : d.on; }

/* que regula el deslizador de este dispositivo (0 = ninguno) */
inline uint8_t capNivel(const Device& d) {
    if (d.caps & CAP_BRIGHTNESS) return CAP_BRIGHTNESS;
    if (d.caps & CAP_SPEED) return CAP_SPEED;
    if (d.caps & CAP_POSITION) return CAP_POSITION;
    return 0;
}

inline int nivel(const Device& d) {
    switch (capNivel(d)) {
        case CAP_BRIGHTNESS: return d.brightness;
        case CAP_SPEED: return d.speed;
        case CAP_POSITION: return d.position;
        default: return -1;
    }
}

/* tiene algo mas que encender y apagar: merece detalle */
inline bool tieneDetalle(const Device& d) { return (d.caps & ~CAP_POWER) != 0; }

inline void estadoTexto(const Device& d, char* out, size_t n) {
    if (d.type == DT_CURTAIN) {
        if (d.position == 0) snprintf(out, n, "Cerrada");
        else if (d.position >= 100) snprintf(out, n, "Abierta");
        else snprintf(out, n, "Abierta \xC2\xB7 %u%%", d.position);
        return;
    }
    if (!d.on) {
        snprintf(out, n, "Apagado");
        return;
    }
    const int v = nivel(d);
    if (v >= 0) snprintf(out, n, "Encendido \xC2\xB7 %d%%", v);
    else snprintf(out, n, "Encendido");
}

inline void alternar(Device& d) {
    if (d.type == DT_CURTAIN) Devices::setPosition(d, d.position > 0 ? 0 : 100);
    else Devices::setPower(d, !d.on);
}

inline void aplicarNivel(Device& d, int v) {
    switch (capNivel(d)) {
        case CAP_BRIGHTNESS: Devices::setBrightness(d, v); break;
        case CAP_SPEED: Devices::setSpeed(d, v); break;
        case CAP_POSITION: Devices::setPosition(d, v); break;
    }
}

inline uint16_t colorDe(const Device& d) { return rgb565(d.r, d.g, d.b); }

/* un color muy claro (blanco, amarillo) necesita el icono oscuro encima */
inline bool esClaro(const Device& d) { return (54 * d.r + 183 * d.g + 19 * d.b) / 256 > 170; }

/* huella del estado de todos: si cambia (voz, web, rutina), hay que redibujar */
inline uint32_t huella() {
    uint32_t h = Devices::count();
    for (uint8_t i = 0; i < Devices::count(); i++) {
        const Device& d = *Devices::get(i);
        h = h * 31 + d.id + d.on * 7 + d.brightness * 11 + d.position * 13 + d.speed * 17 + d.r + d.g * 3 + d.b * 5 + d.dir;
    }
    return h;
}

}  // namespace vista

#endif  // UI_EQUIPO_VISTA_H
