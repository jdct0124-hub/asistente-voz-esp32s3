// ============================================================================
//  api.cpp
// ============================================================================
#include "api.h"
#include "config.h"
#include "settings.h"
#include "devices.h"
#include "command_engine.h"
#include "net.h"
#include "voice.h"
#include "web_ui.h"
#include <WebServer.h>
#include <uri/UriBraces.h>
#include <ArduinoJson.h>
#include <WiFi.h>

namespace {

WebServer server(HTTP_PORT);

// --- helpers -------------------------------------------------------------------
void sendJson(const JsonDocument &doc, int code = 200) {
  String out; serializeJson(doc, out);
  server.send(code, "application/json", out);
}
void sendOk()  { server.send(200, "application/json", "{\"ok\":true}"); }
void sendErr(const String &msg, int code = 400) {
  JsonDocument d; d["ok"] = false; d["error"] = msg; sendJson(d, code);
}
bool readBody(JsonDocument &doc) {
  DeserializationError e = deserializeJson(doc, server.arg("plain"));
  if (e) { sendErr("JSON invalido"); return false; }
  return true;
}
void publishMqtt(const Device &d) {
  int nivel = (d.caps & CAP_BRIGHTNESS) ? d.brightness : (d.caps & CAP_POSITION) ? d.position : (d.caps & CAP_SPEED) ? d.speed : 100;
  Net::mqttPublishDevice(d.name, d.on, nivel);
}

// --- rutas ----------------------------------------------------------------------
void hRoot() {
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Cache-Control", "no-cache");
  server.send_P(200, "text/html", (const char *)WEB_UI_GZ, WEB_UI_GZ_LEN);
}

void hStatus() {
  JsonDocument d;
  d["fw"] = FW_VERSION; d["uptime"] = millis() / 1000;
  d["heap"] = ESP.getFreeHeap(); d["psram"] = ESP.getFreePsram();
  JsonObject w = d["wifi"].to<JsonObject>();
  w["mode"] = Net::mode() == NET_PORTAL ? "portal" : "sta";
  w["connected"] = Net::connected(); w["ssid"] = Net::connected() ? WiFi.SSID() : cfg.ssid;
  w["ip"] = Net::ip(); w["rssi"] = Net::rssi(); w["pct"] = Net::signalPct();
  w["host"] = String(HOSTNAME) + ".local"; w["lastFail"] = Net::lastFail();
  w["apSsid"] = AP_SSID;
  JsonObject a = d["assistant"].to<JsonObject>();
  a["state"] = Voice::stateName(); a["wake"] = cfg.wakeWord; a["requireWake"] = cfg.requireWake;
  a["wakeMode"] = cfg.wakeMode; a["wakeOffline"] = Voice::offlineWakeWord(); a["srReady"] = Voice::offlineReady();
  a["wakeSens"] = cfg.wakeSens;
  a["nivel"] = Voice::nivel(); a["umbral"] = Voice::umbral(); a["ruido"] = Voice::ruido(); a["pico"] = Voice::pico();
  a["heard"] = Voice::lastHeard(); a["cycleMs"] = Voice::lastCycleMs();
  size_t ab; Voice::audio(ab); a["audioBytes"] = ab; a["audioSec"] = ab / 2.0f / SAMPLE_RATE;
  a["witConfigured"] = cfg.witToken.length() > 0;
  JsonObject dv = d["devices"].to<JsonObject>();
  int on = 0; for (uint8_t i = 0; i < Devices::count(); i++) if (Devices::get(i)->on) on++;
  dv["total"] = Devices::count(); dv["on"] = on;
  dv["pwmUsed"] = Devices::pwmChannelsUsed(); dv["pwmMax"] = LEDC_MAX_CHANNELS;
  d["mqtt"] = Net::mqttConnected();
  CommandEngine::historyToJson(d["history"].to<JsonArray>());
  sendJson(d);
}

void hDevicesGet() {
  JsonDocument d; JsonArray a = d.to<JsonArray>();
  for (uint8_t i = 0; i < Devices::count(); i++) Devices::toJson(*Devices::get(i), a.add<JsonObject>());
  sendJson(d);
}

void hDevicesPost() {
  JsonDocument body; if (!readBody(body)) return;
  String err; uint8_t id = Devices::create(body.as<JsonObjectConst>(), err);
  if (!id) return sendErr(err);
  JsonDocument d; d["ok"] = true; d["id"] = id; sendJson(d);
}

void hDevicePut() {
  uint8_t id = server.pathArg(0).toInt();
  JsonDocument body; if (!readBody(body)) return;
  String err;
  if (!Devices::update(id, body.as<JsonObjectConst>(), err)) return sendErr(err);
  sendOk();
}

void hDeviceDelete() {
  if (!Devices::remove(server.pathArg(0).toInt())) return sendErr("Dispositivo no encontrado", 404);
  sendOk();
}

void hDeviceState() {
  Device *d = Devices::byId(server.pathArg(0).toInt());
  if (!d) return sendErr("Dispositivo no encontrado", 404);
  JsonDocument b; if (!readBody(b)) return;
  bool ok = true;
  if (b["stop"] | false)            ok &= Devices::stop(*d);
  if (!b["on"].isNull())            ok &= Devices::setPower(*d, b["on"].as<bool>());
  if (!b["bri"].isNull())           ok &= Devices::setBrightness(*d, b["bri"].as<int>());
  if (!b["r"].isNull() && !b["g"].isNull() && !b["b"].isNull())
                                    ok &= Devices::setColor(*d, b["r"].as<int>(), b["g"].as<int>(), b["b"].as<int>());
  if (!b["pos"].isNull())           ok &= Devices::setPosition(*d, b["pos"].as<int>());
  if (!b["spd"].isNull())           ok &= Devices::setSpeed(*d, b["spd"].as<int>());
  if (!b["dir"].isNull())           ok &= Devices::setDirection(*d, b["dir"].as<bool>());
  if (!ok) return sendErr("El dispositivo no tiene esa capacidad");
  publishMqtt(*d);
  JsonDocument out; Devices::toJson(*d, out.to<JsonObject>()); sendJson(out);
}

void hGpio() {
  JsonDocument d;
  Devices::gpioToJson(d["pins"].to<JsonArray>());
  d["pwmUsed"] = Devices::pwmChannelsUsed(); d["pwmMax"] = LEDC_MAX_CHANNELS;
  JsonArray t = d["types"].to<JsonArray>();
  for (int i = 0; i < DT__N; i++) {
    JsonObject o = t.add<JsonObject>();
    o["key"] = DEV_TYPES[i].key; o["label"] = DEV_TYPES[i].label; o["nPins"] = DEV_TYPES[i].nPins;
    o["capsAllowed"] = DEV_TYPES[i].capsAllowed; o["capsDefault"] = DEV_TYPES[i].capsDefault;
    JsonArray r = o["roles"].to<JsonArray>();
    for (int k = 0; k < DEV_TYPES[i].nPins; k++) r.add(DEV_TYPES[i].pinRoles[k]);
    JsonArray p = o["pwm"].to<JsonArray>();
    for (int k = 0; k < DEV_TYPES[i].nPins; k++) p.add(DEV_TYPES[i].pwmPins[k]);
  }
  sendJson(d);
}

void hWifiScan() {
  JsonDocument d;
  JsonArray a = d["networks"].to<JsonArray>();
  if (server.hasArg("start")) { Net::startScan(); d["scanning"] = true; return sendJson(d); }
  if (!Net::scanToJson(a)) { d.remove("networks"); d["scanning"] = true; }
  sendJson(d);
}

void hWifiConnect() {
  JsonDocument b; if (!readBody(b)) return;
  String ssid = b["ssid"] | ""; ssid.trim();
  if (ssid.length() == 0) return sendErr("Falta el nombre de la red");
  Net::requestConnect(ssid, b["pass"] | "");
  sendOk();
}

void hWifiTest() {
  JsonDocument d;
  WifiTest t = Net::testState();
  d["state"] = t == WT_PENDING || t == WT_RUNNING ? "connecting" : t == WT_OK ? "connected" : t == WT_FAIL ? "failed" : "idle";
  d["msg"] = Net::testMessage();
  sendJson(d);
}

void hWifiDisconnect() { Net::disconnect(); sendOk(); }

void hSettingsGet() {
  JsonDocument d;
  d["witConfigured"] = cfg.witToken.length() > 0;
  d["witHint"] = cfg.witToken.length() > 4 ? "…" + cfg.witToken.substring(cfg.witToken.length() - 4) : "";
  d["witLang"] = cfg.witLang;
  d["aioUser"] = cfg.aioUser; d["aioConfigured"] = cfg.aioKey.length() > 0;
  d["wake"] = cfg.wakeWord; d["requireWake"] = cfg.requireWake;
  d["wakeMode"] = cfg.wakeMode; d["wakeOffline"] = Voice::offlineWakeWord(); d["srReady"] = Voice::offlineReady();
  d["wakeSens"] = cfg.wakeSens;
  sendJson(d);
}

void hSettingsPut() {
  JsonDocument b; if (!readBody(b)) return;
  if (!b["wit"].isNull())     { String t = b["wit"].as<String>(); t.trim(); if (t.length()) cfg.witToken = t; }
  if (!b["witLang"].isNull())   cfg.witLang = b["witLang"].as<String>();
  if (!b["aioUser"].isNull()) { cfg.aioUser = b["aioUser"].as<String>(); cfg.aioUser.trim(); }
  if (!b["aioKey"].isNull())  { String k = b["aioKey"].as<String>(); k.trim(); if (k.length()) cfg.aioKey = k; }
  if (!b["wake"].isNull())    { String w = b["wake"].as<String>(); w.trim(); if (w.length()) cfg.wakeWord = w; }
  if (!b["requireWake"].isNull()) cfg.requireWake = b["requireWake"].as<bool>();
  if (!b["wakeMode"].isNull()) {
    String m = b["wakeMode"].as<String>();
    if (m == "offline" || m == "online" || m == "none") { cfg.wakeMode = m; cfg.requireWake = (m != "none"); }
  }
  if (!b["wakeSens"].isNull()) { cfg.wakeSens = constrain(b["wakeSens"].as<int>(), 0, 2); Voice::setWakeSensitivity(cfg.wakeSens); }
  if (b["clearWit"] | false)  cfg.witToken = "";
  Settings::save();
  Voice::setEnabled(Net::connected() && cfg.witToken.length() > 0);
  sendOk();
}

void hWitTest() {
  String det; bool ok = Net::witTest(det);
  JsonDocument d; d["ok"] = ok; d["msg"] = det; sendJson(d);
}

void hListen()  { Voice::listenNow(); sendOk(); }
void hRecord()  { Voice::recordSample(); sendOk(); }
void hRecal()   { Voice::recalibrate(); sendOk(); }

void hCommand() {
  JsonDocument b; if (!readBody(b)) return;
  String text = b["text"] | "";
  if (text.length() == 0) return sendErr("Falta el texto");
  CmdResult r = CommandEngine::run(text, "web");
  if (r.ok && r.devId) { Device *d = Devices::byId(r.devId); if (d) publishMqtt(*d); }
  JsonDocument d;
  d["ok"] = r.ok; d["entendido"] = r.entendido; d["texto"] = r.texto; d["dispositivo"] = r.dispositivo;
  d["intencion"] = r.intencion; d["parametro"] = r.parametro; d["mensaje"] = r.mensaje;
  sendJson(d);
}

void hAudioWav() {
  size_t datos; const uint8_t *buf = Voice::audio(datos);
  if (!datos || !buf) return server.send(404, "text/plain", "Aun no hay grabacion");
  uint8_t h[44];
  const uint32_t rate = SAMPLE_RATE, riff = datos + 36, fmtLen = 16, bps = rate * 2;
  const uint16_t pcm = 1, ch = 1, align = 2, bits = 16;
  memcpy(h, "RIFF", 4); memcpy(h + 4, &riff, 4); memcpy(h + 8, "WAVEfmt ", 8); memcpy(h + 16, &fmtLen, 4);
  memcpy(h + 20, &pcm, 2); memcpy(h + 22, &ch, 2); memcpy(h + 24, &rate, 4); memcpy(h + 28, &bps, 4);
  memcpy(h + 32, &align, 2); memcpy(h + 34, &bits, 2); memcpy(h + 36, "data", 4); memcpy(h + 40, &datos, 4);
  const uint32_t total = datos + 44;
  uint32_t desde = 0, hasta = total - 1; int code = 200;
  if (server.hasHeader("Range")) {                       // Safari exige rangos
    String r = server.header("Range");
    if (r.startsWith("bytes=")) {
      r = r.substring(6); int g = r.indexOf('-');
      if (g >= 0) {
        desde = r.substring(0, g).toInt(); String fin = r.substring(g + 1);
        if (fin.length()) hasta = fin.toInt();
        if (hasta >= total) hasta = total - 1;
        if (desde > hasta) { desde = 0; hasta = total - 1; }
        code = 206;
      }
    }
  }
  server.sendHeader("Accept-Ranges", "bytes"); server.sendHeader("Cache-Control", "no-store");
  if (code == 206) server.sendHeader("Content-Range", "bytes " + String(desde) + "-" + String(hasta) + "/" + String(total));
  server.setContentLength(hasta - desde + 1);
  server.send(code, "audio/wav", "");
  static uint8_t tmp[2048];                              // copia PSRAM -> RAM interna antes de TCP
  uint32_t pos = desde;
  while (pos <= hasta) {
    uint32_t n = 0;
    while (n < sizeof(tmp) && pos <= hasta) { tmp[n++] = pos < 44 ? h[pos] : buf[pos - 44]; pos++; }
    server.sendContent((const char *)tmp, n);
    if (!server.client().connected()) break;
  }
}

void hRestart() { sendOk(); delay(300); ESP.restart(); }

void hNotFound() {
  // Portal cautivo: cualquier dominio lleva a la interfaz.
  if (Net::mode() == NET_PORTAL && !server.uri().startsWith("/api")) {
    server.sendHeader("Location", "http://" + WiFi.softAPIP().toString() + "/", true);
    server.send(302, "text/plain", "");
    return;
  }
  sendErr("Ruta no encontrada", 404);
}

} // namespace

namespace Api {

void begin() {
  server.on("/", HTTP_GET, hRoot);
  server.on("/api/status", HTTP_GET, hStatus);
  server.on("/api/devices", HTTP_GET, hDevicesGet);
  server.on("/api/devices", HTTP_POST, hDevicesPost);
  server.on(UriBraces("/api/devices/{}"), HTTP_PUT, hDevicePut);
  server.on(UriBraces("/api/devices/{}"), HTTP_DELETE, hDeviceDelete);
  server.on(UriBraces("/api/devices/{}/state"), HTTP_POST, hDeviceState);
  server.on("/api/gpio", HTTP_GET, hGpio);
  server.on("/api/wifi/scan", HTTP_GET, hWifiScan);
  server.on("/api/wifi/connect", HTTP_POST, hWifiConnect);
  server.on("/api/wifi/test", HTTP_GET, hWifiTest);
  server.on("/api/wifi/disconnect", HTTP_POST, hWifiDisconnect);
  server.on("/api/settings", HTTP_GET, hSettingsGet);
  server.on("/api/settings", HTTP_PUT, hSettingsPut);
  server.on("/api/wit/test", HTTP_POST, hWitTest);
  server.on("/api/assistant/listen", HTTP_POST, hListen);
  server.on("/api/assistant/record", HTTP_POST, hRecord);
  server.on("/api/assistant/recalibrate", HTTP_POST, hRecal);
  server.on("/api/assistant/command", HTTP_POST, hCommand);
  server.on("/audio.wav", HTTP_GET, hAudioWav);
  server.on("/api/system/restart", HTTP_POST, hRestart);
  server.onNotFound(hNotFound);
  static const char *cab[] = { "Range" };
  server.collectHeaders(cab, 1);
  server.begin();
  Serial.printf("[api] servidor web en puerto %d\n", HTTP_PORT);
}

void loop() { server.handleClient(); }

} // namespace Api
