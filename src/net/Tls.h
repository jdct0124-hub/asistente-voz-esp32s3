/*
 * Tls.h — Conexiones TLS con el certificado comprobado (v5).
 *
 * Antes se usaba setInsecure(): quien controlara la red (un router o una
 * WiFi publica) podia hacerse pasar por api.wit.ai, quedarse el token y
 * recibir el audio. Ahora se valida contra el paquete de CAs raiz que ya
 * trae el core (x509_crt_bundle, el mismo de ESP-IDF).
 *
 * La validacion necesita la hora: sin NTP los certificados parecen "aun no
 * validos". Por eso horaValida() se comprueba antes de conectar.
 *
 * begin() hace ademas que mbedTLS pida sus buferes grandes (>= 2 KB) a la
 * PSRAM: el handshake necesitaba ~50 KB de RAM interna CONTIGUA y, con la
 * RAM troceada tras dias de uso, la voz fallaba con HTTP -1 (A5).
 */
#ifndef NET_TLS_H
#define NET_TLS_H

#include <NetworkClientSecure.h>

namespace tls {

void begin();                              /* una vez, antes de la primera conexion */
void configurar(NetworkClientSecure& c);   /* CAs del core + tiempo de espera */
bool horaValida();                         /* reloj puesto (NTP): se pueden validar fechas */

}  // namespace tls

#endif  // NET_TLS_H
