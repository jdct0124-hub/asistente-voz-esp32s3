// ============================================================================
//  command_engine.h - Texto -> intencion -> dispositivo -> capacidad -> accion
// ----------------------------------------------------------------------------
//  Flujo:
//    1. normalizar el texto
//    2. extraer ENTIDADES: numero/porcentaje, color, "todo"
//    3. detectar la INTENCION por palabras clave (encender, apagar, subir...)
//    4. elegir el DISPOSITIVO puntuando nombre + alias de tipo, filtrando por
//       la capacidad que la intencion necesita
//    5. ejecutar sobre la capacidad y devolver un resultado explicable
//  No hay una funcion por dispositivo: todo pasa por las capacidades.
// ============================================================================
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

enum Intent : uint8_t {
  IN_NONE = 0, IN_ON, IN_OFF, IN_SET_LEVEL, IN_INC, IN_DEC, IN_SET_COLOR,
  IN_OPEN, IN_CLOSE, IN_STOP, IN_DIRECTION, IN_TOGGLE
};

struct CmdResult {
  bool     ok = false;
  bool     entendido = false;       // se identifico al menos la intencion
  String   texto;                   // lo que dijo wit.ai
  String   dispositivo;             // nombre del dispositivo elegido ("todos" si aplica)
  uint8_t  devId = 0;
  String   intencion;               // "encender", "apagar", "brillo", "color", ...
  String   parametro;               // "70%", "azul (0,0,255)", "adelante"
  String   mensaje;                 // frase para el usuario (exito o error)
  uint32_t ms = 0;                  // cuando ocurrio (millis)
  String   origen;                  // "voz" | "web"
};

namespace CommandEngine {
  // Interpreta y EJECUTA. 'origen' solo se guarda para el historial.
  CmdResult run(const String &texto, const char *origen);

  // Historial reciente para el panel (mas nuevo primero).
  void historyToJson(JsonArray a);
  const CmdResult *last();
}
