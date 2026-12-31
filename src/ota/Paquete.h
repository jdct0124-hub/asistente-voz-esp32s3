/*
 * Paquete.h — Formato de una actualizacion firmada (.avota) y su cabecera.
 *
 *   0   8   "AVOTA1\0\0"
 *   8   4   bytes del firmware (u32, little endian)
 *   12  4   perfil: 0 = sin LLM, 1 = con LLM (no se instala en el otro)
 *   16  16  version "5.0.1" (terminada en \0)
 *   32  64  firma ECDSA P-256 (r || s) del SHA-256 del firmware
 *   96  ...  firmware.bin tal cual lo genera arduino-cli
 *
 * La firma la hace tools/firmar_ota.py con la clave privada, que nunca entra
 * en el repositorio; la placa solo lleva la publica (ClavePublica.h). Puro.
 */
#ifndef OTA_PAQUETE_H
#define OTA_PAQUETE_H

#include <stddef.h>
#include <stdint.h>

namespace ota {

constexpr size_t   kCabecera = 96;
constexpr size_t   kFirma = 64;
constexpr uint32_t kMaxFirmware = 0x300000;   /* el tamano de app0/app1 */

struct Cabecera {
    uint32_t bytes = 0;
    uint32_t perfil = 0;
    char     version[16] = "";
    uint8_t  firma[kFirma] = {};
};

enum class Error : uint8_t { NINGUNO, MAGIC, TAMANO, VERSION, PERFIL, ANTIGUA };

/* Lee y valida los primeros kCabecera bytes. perfilPlaca = CON_LLM. */
Error leerCabecera(const uint8_t* buf, size_t n, uint32_t perfilPlaca, Cabecera& out);
/* <0, 0, >0 como strcmp, por numeros: "5.0.10" > "5.0.9". */
int compararVersion(const char* a, const char* b);
/* No se instala una version igual o mas vieja salvo que se fuerce. */
Error comprobarVersion(const char* nueva, const char* actual, bool forzar);
const char* textoError(Error e);

/* La firma va en crudo (r || s, 32 + 32 bytes); mbedtls_pk_verify la quiere
 * en DER: SEQUENCE { INTEGER r, INTEGER s }. Devuelve los bytes escritos. */
constexpr size_t kFirmaDerMax = 72;
size_t firmaDer(const uint8_t crudo[kFirma], uint8_t out[kFirmaDerMax]);

}  // namespace ota

#endif  // OTA_PAQUETE_H
