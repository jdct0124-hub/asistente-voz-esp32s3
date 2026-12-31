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
  String apPass;                // v5: clave WPA2 del portal, propia de cada placa
};

extern Config cfg;

// v5 (A8): la tarea de voz (nucleo 1) lee el token y el modo mientras la web
// (loopTask) puede cambiarlos. Quien ESCRIBA en cfg.witToken o cfg.wakeMode
// lo hace con un Settings::Bloqueo vivo; la voz lee solo con las copias.
enum class ModoVoz : uint8_t { OFFLINE, ONLINE, NINGUNO };

namespace Settings {
  void load();
  void save();
  void saveLastFail(const String &msg);

  struct Bloqueo { Bloqueo(); ~Bloqueo(); Bloqueo(const Bloqueo &) = delete; Bloqueo &operator=(const Bloqueo &) = delete; };
  size_t  copiarToken(char *out, size_t cap);   // longitud copiada (0 = sin token)
  ModoVoz modoVoz();
}
