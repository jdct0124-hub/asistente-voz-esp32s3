#include "settings.h"
#include <Preferences.h>

Config cfg;
static Preferences prefs;

namespace Settings {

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
  prefs.end();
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
