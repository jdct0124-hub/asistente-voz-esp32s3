/*
 * Ota.h — Actualizacion en campo, firmada y con vuelta atras (v5, C2).
 *
 *   web (POST /api/ota, el .avota)  ─┐
 *   URL (POST /api/ota/url, HTTPS) ──┴─> cabecera -> Update (app1/app0) + SHA-256
 *                                         -> firma ECDSA con ClavePublica.h
 *                                         -> bien: arranca la nueva / mal: se descarta
 *
 * Vuelta atras: la imagen nueva arranca "pendiente de validar". Si se
 * reinicia antes de OTA_VALIDAR_MS (panic, watchdog, corte), el bootloader
 * vuelve sola a la anterior. Pasado ese tiempo funcionando, se da por buena.
 *
 * Todo se llama desde loopTask, salvo la descarga por URL, que va en su
 * propia tarea (cada trozo pasa por el mismo recibir()).
 */
#ifndef OTA_OTA_H
#define OTA_OTA_H

#include <stddef.h>
#include <stdint.h>

namespace ota {

enum class Fase : uint8_t { LIBRE, RECIBIENDO, LISTO, ERROR };

struct Estado {
    Fase     fase = Fase::LIBRE;
    uint32_t hechos = 0, total = 0;
    char     version[16] = "";
    char     msg[80] = "";
};

void begin();                        /* tras arrancar: si la imagen es nueva, vigila */
void loop();                         /* valida la imagen nueva; reinicia tras instalar */
bool disponible();                   /* hay clave publica: se aceptan paquetes */
bool pendienteDeValidar();

/* Subida por trozos (la web). forzar = permitir instalar una version vieja. */
bool empezar(bool forzar);
bool recibir(const uint8_t* datos, size_t n);
bool terminar();                     /* comprueba la firma; si vale, reinicia en ~2 s */
void abortar(const char* motivo);

bool desdeUrl(const char* url, bool forzar);   /* lanza la tarea de descarga */
Estado estado();                     /* copia (la tarea de descarga la va cambiando) */

}  // namespace ota

#endif  // OTA_OTA_H
