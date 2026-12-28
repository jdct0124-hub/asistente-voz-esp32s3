// ============================================================================
//  settings.h - Credenciales y ajustes en NVS (Preferences)
// ----------------------------------------------------------------------------
//  Por que NVS y no LittleFS para esto: son pocos valores, pequenos, que se
//  escriben casi nunca, y NVS hace wear-leveling por clave y puede cifrarse.
//  Usa el MISMO namespace/claves que la v1, asi la placa conserva lo que ya
//  tenias configurado al actualizar.
// ============================================================================
#pragma once
#include <Arduino.h>

struct Config {
  String ssid, pass;
  String witToken, witLang;
  String aioUser, aioKey;
  String wakeWord;              // palabra personalizada (modo online, via wit.ai)
  bool   requireWake;           // compatibilidad v1/v2
  String wakeMode;              // "offline" (ESP-SR), "online" (wit.ai), "none"
  int    wakeSens;              // 0 baja, 1 normal, 2 alta (solo offline)
  String lastFail;              // motivo del ultimo fallo WiFi (para mostrarlo)
};

extern Config cfg;

namespace Settings {
  void load();
  void save();
  void saveLastFail(const String &msg);
}
