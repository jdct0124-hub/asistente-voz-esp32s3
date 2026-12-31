/*
 * pui_iconos.h — Iconos de PantallaUI, alfa de 4 bits.
 * GENERADO por tools/gen_iconos.py: no editar a mano.
 */
#ifndef PUI_ICONOS_H
#define PUI_ICONOS_H

#include <stdint.h>

namespace pui {

enum class Icono : uint8_t {
    CHAT,
    EQUIPOS,
    ESTADO,
    AJUSTES,
    ATRAS,
    ADELANTE,
    ABAJO,
    CERRAR,
    QR,
    MIC,
    ENVIAR,
    BORRAR,
    MAYUS,
    MAYUS_FIJA,
    WIFI,
    WIFI_OFF,
    CANDADO,
    OJO,
    OJO_NO,
    REFRESCAR,
    CHECK,
    AVISO,
    INFO,
    POWER,
    RELOJ,
    LED,
    BOMBILLA,
    RGB,
    TIRA,
    VENTILADOR,
    PERSIANA,
    ENCHUFE,
    PLAY,
    MAS,
    PAPELERA,
    N
};

namespace iconos {
/* Datos por filas, dos píxeles por byte (el de la izquierda en el nibble alto). */
extern const uint8_t DATOS24[(int)Icono::N][288];
extern const uint8_t DATOS16[(int)Icono::N][128];
}  // namespace iconos

}  // namespace pui

#endif  // PUI_ICONOS_H
