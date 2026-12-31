#include "settings.h"
#include <Preferences.h>
#include <esp_random.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

Config cfg;
static Preferences prefs;

namespace {
SemaphoreHandle_t cerrojo() {   // se crea al primer uso, no en la inicializacion estatica
  static SemaphoreHandle_t m = xSemaphoreCreateMutex();
  return m;
}

// 10 caracteres sin los que se confunden al leerlos de la pantalla (0/O, 1/l/I)
String claveNueva() {
  static const char kAlfabeto[] = "abcdefghjkmnpqrstuvwxyz23456789";
  String s;
  for (int i = 0; i < 10; i++) s += kAlfabeto[esp_random() % (sizeof kAlfabeto - 1)];
  return s;
}
}  // namespace

namespace Settings {

Bloqueo::Bloqueo() { xSemaphoreTake(cerrojo(), portMAX_DELAY); }
Bloqueo::~Bloqueo() { xSemaphoreGive(cerrojo()); }

size_t copiarToken(char *out, size_t cap) {
  Bloqueo b;
  return strlcpy(out, cfg.witToken.c_str(), cap) < cap ? cfg.witToken.length() : 0;
}

ModoVoz modoVoz() {
  Bloqueo b;
  return cfg.wakeMode == "offline" ? ModoVoz::OFFLINE : cfg.wakeMode == "online" ? ModoVoz::ONLINE : ModoVoz::NINGUNO;
}

void load() {
  prefs.begin("asistente", true);
  cfg.ssid        = prefs.getString("ssid", "");
  cfg.pass        = prefs.getString("pass", "");
  cfg.witToken    = prefs.getString("wit", "");
  cfg.witLang     = prefs.getString("witlang", "es");
  cfg.aioUser     = prefs.getString("aiouser", "");
  cfg.aioKey      = prefs.getString("aiokey", "");
  cfg.wakeWord    = prefs.getString("wake", "computadora");
  cfg.requireWake = prefs.getBool("reqwake", true);
  cfg.wakeMode    = prefs.getString("wakemode", "offline");
  cfg.wakeSens    = prefs.getInt("wakesens", 2);
  cfg.lastFail    = prefs.getString("lastfail", "");
  cfg.apPass      = prefs.getString("appass", "");
  prefs.end();
  if (cfg.apPass.length() < 8) {                 // primer arranque: clave propia del portal
    cfg.apPass = claveNueva();
    prefs.begin("asistente", false);
    prefs.putString("appass", cfg.apPass);
    prefs.end();
  }
}

void save() {
  prefs.begin("asistente", false);
  prefs.putString("ssid", cfg.ssid);
  prefs.putString("pass", cfg.pass);
  prefs.putString("wit", cfg.witToken);
  prefs.putString("witlang", cfg.witLang);
  prefs.putString("aiouser", cfg.aioUser);
  prefs.putString("aiokey", cfg.aioKey);
  prefs.putString("wake", cfg.wakeWord);
  prefs.putBool("reqwake", cfg.requireWake);
  prefs.putString("wakemode", cfg.wakeMode);
  prefs.putInt("wakesens", cfg.wakeSens);
  prefs.end();
}

void saveLastFail(const String &msg) {
  cfg.lastFail = msg;
  prefs.begin("asistente", false);
  prefs.putString("lastfail", msg);
  prefs.end();
}

} // namespace Settings
