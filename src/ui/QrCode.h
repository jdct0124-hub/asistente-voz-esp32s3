/*
 * QrCode.h — Codifica un texto corto (la URL de la web) en un QR.
 *
 * Usa el componente "qrcode" de Espressif que ya trae el core esp32 3.x
 * (qrcodegen de Nayuki). Su API entrega la matriz en una llamada de vuelta y
 * la libera al terminar, asi que aqui se copia a un mapa de bits propio.
 */
#ifndef UI_QR_CODE_H
#define UI_QR_CODE_H

#include <stdint.h>

namespace qr {

constexpr int kMaxVersion = 6;                     /* 41 x 41: URL de hasta ~100 bytes */
constexpr int kMaxSide = 17 + 4 * kMaxVersion;

struct Code {
    int     side = 0;                              /* 0 = no hay codigo */
    uint8_t bits[(kMaxSide * kMaxSide + 7) / 8] = {};
    bool    at(int x, int y) const;                /* true = modulo negro */
};

/* false si no cabe o falta memoria (out queda vacio). */
bool encode(const char* text, Code& out);

}  // namespace qr

#endif  // UI_QR_CODE_H
