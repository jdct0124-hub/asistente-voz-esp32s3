// ============================================================================
//  api.h - Servidor HTTP + API REST (JSON)
// ----------------------------------------------------------------------------
//  v5: todo /api/... exige la cookie de sesion (salvo /api/auth), y las
//  peticiones con cuerpo exigen Content-Type JSON y el mismo origen (CSRF).
//  GET  /                         interfaz web (gzip, en flash; publica)
//  GET  /api/auth                 {paired, espera}       (publica)
//  POST /api/auth                 {pin} -> cookie        (publica)
//  POST /api/auth/logout          cierra TODAS las sesiones
//  POST /api/ota                  sube un .avota (multipart)   ?forzar=1
//  POST /api/ota/url              {url, forzar}  descarga HTTPS y lo instala
//  GET  /api/ota                  {fase, hechos, total, version, msg}
//  GET  /api/diag                 serie, version, reinicios, memoria, modo seguro
//  POST /api/system/factory-reset {confirm:"BORRAR"}
//  GET  /api/status               estado global (la web lo sondea cada 1 s)
//  GET  /api/devices              lista
//  POST /api/devices              crea   {name,type,caps,pins[],invert}
//  PUT  /api/devices/{id}         edita  (mismo cuerpo)
//  DEL  /api/devices/{id}         borra (libera GPIO/PWM)
//  POST /api/devices/{id}/state   {on|bri|r,g,b|pos|spd|dir|stop}
//  GET  /api/gpio                 tabla de pines + ocupacion + tipos
//  GET  /api/wifi/scan            {scanning} | {networks[]}
//  POST /api/wifi/connect         {ssid,pass}   -> prueba en segundo plano
//  GET  /api/wifi/test            {state,msg}
//  POST /api/wifi/disconnect
//  GET  /api/settings             (el token nunca se devuelve entero)
//  PUT  /api/settings             {wit,witLang,aioUser,aioKey,wake,requireWake}
//  POST /api/wit/test
//  POST /api/assistant/listen     escucha ahora (sin wake word)
//  POST /api/assistant/record     graba 5 s para /audio.wav   (solo MODO_SERVICIO)
//  POST /api/assistant/command    {text}  prueba el motor sin hablar
//  POST /api/assistant/recalibrate
//  GET  /audio.wav                ultima grabacion (Range)    (solo MODO_SERVICIO)
//  POST /api/system/restart
// ============================================================================
#pragma once
#include <Arduino.h>

namespace Api {
  void begin();
  void loop();

  const char *pin();          // PIN de emparejamiento de la web (en la pantalla)
  void        cerrarSesiones();
  int         sesiones();     // navegadores emparejados
}
