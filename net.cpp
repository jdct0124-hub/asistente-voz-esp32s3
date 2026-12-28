// ============================================================================
//  net.cpp
// ============================================================================
#include "net.h"
#include "config.h"
#include "settings.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include "Adafruit_MQTT.h"
#include "Adafruit_MQTT_Client.h"

namespace {

NetMode   netMode = NET_BOOT;
DNSServer dns;
volatile uint8_t lastReason = 0;
WifiTest  test = WT_IDLE;
String    testMsg;
uint32_t  restartAt = 0;
uint32_t  lastReconnect = 0;
bool      scanning = false;

WiFiClient            mqttClient;
Adafruit_MQTT_Client *mqtt = nullptr;
uint32_t              mqttLastTry = 0;

String reasonText(uint8_t r) {
  switch (r) {
    case WIFI_REASON_AUTH_EXPIRE: case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_HANDSHAKE_TIMEOUT: case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
      return "Contrasena incorrecta (el router rechazo la clave)";
    case WIFI_REASON_NO_AP_FOUND:
      return "No se encontro la red (¿es de 5 GHz, esta oculta o muy lejos?)";
    case WIFI_REASON_ASSOC_FAIL: case WIFI_REASON_ASSOC_EXPIRE:
      return "El router rechazo la asociacion (¿filtro MAC o router lleno?)";
    case WIFI_REASON_BEACON_TIMEOUT: case WIFI_REASON_CONNECTION_FAIL:
      return "Senal debil o inestable: acerca la placa al router";
    case 0:  return "Sin respuesta del router (tiempo agotado)";
    default: return "Fallo de conexion";
  }
}

void onEvent(WiFiEvent_t ev, WiFiEventInfo_t info) {
  if (ev == ARDUINO_EVENT_WIFI_STA_DISCONNECTED) lastReason = info.wifi_sta_disconnected.reason;
}

void startPortal() {
  netMode = NET_PORTAL;
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(AP_SSID);
  dns.start(53, "*", WiFi.softAPIP());
  Serial.printf("[net] PORTAL: conectate a \"%s\" y abre http://%s\n", AP_SSID, WiFi.softAPIP().toString().c_str());
  if (cfg.lastFail.length()) Serial.printf("[net] ultimo fallo: %s\n", cfg.lastFail.c_str());
}

void startMdns() {
  if (MDNS.begin(HOSTNAME)) { MDNS.addService("http", "tcp", 80); Serial.printf("[net] http://%s.local\n", HOSTNAME); }
}

// Conecta con diagnostico. keepAp = true mantiene el AP (prueba desde el portal).
bool tryConnect(bool keepAp) {
  if (cfg.ssid.length() == 0) { Settings::saveLastFail("No hay red configurada"); return false; }
  WiFi.persistent(false);
  WiFi.mode(keepAp ? WIFI_AP_STA : WIFI_STA);
  WiFi.setHostname(HOSTNAME);
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
  WiFi.setMinSecurity(WIFI_AUTH_WPA_PSK);

  int n = WiFi.scanNetworks(false, true), idx = -1;
  for (int i = 0; i < n; i++)
    if (WiFi.SSID(i) == cfg.ssid && (idx < 0 || WiFi.RSSI(i) > WiFi.RSSI(idx))) idx = i;
  if (idx < 0) {
    WiFi.scanDelete();
    Settings::saveLastFail("No se encontro la red \"" + cfg.ssid + "\" (el ESP32 solo usa 2.4 GHz)");
    return false;
  }
  int32_t canal = WiFi.channel(idx);
  uint8_t bssid[6]; memcpy(bssid, WiFi.BSSID(idx), 6);
  Serial.printf("[net] \"%s\" canal %d, %d dBm\n", cfg.ssid.c_str(), canal, WiFi.RSSI(idx));
  WiFi.scanDelete();

  for (int intento = 1; intento <= CONNECT_ATTEMPTS; intento++) {
    lastReason = 0;
    WiFi.disconnect(false, true);
    delay(200);
    WiFi.begin(cfg.ssid.c_str(), cfg.pass.c_str(), canal, bssid, true);
    uint32_t t0 = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < CONNECT_TIMEOUT_MS) {
      if (keepAp) dns.processNextRequest();
      delay(100);
    }
    if (WiFi.status() == WL_CONNECTED) { Settings::saveLastFail(""); return true; }
    Serial.printf("[net] intento %d fallo (%d: %s)\n", intento, lastReason, reasonText(lastReason).c_str());
    if (lastReason == WIFI_REASON_AUTH_FAIL || lastReason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT) break;
  }
  Settings::saveLastFail(reasonText(lastReason) + " [codigo " + String(lastReason) + "]");
  WiFi.disconnect(false, true);
  return false;
}

void mqttEnsure() {
  if (cfg.aioUser.length() == 0 || cfg.aioKey.length() == 0) return;
  if (!mqtt) mqtt = new Adafruit_MQTT_Client(&mqttClient, AIO_SERVER, AIO_SERVERPORT, cfg.aioUser.c_str(), cfg.aioKey.c_str());
  if (mqtt->connected()) return;
  if (millis() - mqttLastTry < 30000) return;
  mqttLastTry = millis();
  int8_t ret = mqtt->connect();
  if (ret != 0) { mqtt->disconnect(); Serial.printf("[mqtt] %s\n", mqtt->connectErrorString(ret)); }
  else Serial.println("[mqtt] conectado");
}

} // namespace

namespace Net {

void begin() {
  WiFi.onEvent(onEvent);
  if (tryConnect(false)) {
    netMode = NET_CONNECTED;
    Serial.printf("[net] WiFi OK  IP %s\n", WiFi.localIP().toString().c_str());
    startMdns();
  } else {
    Serial.printf("[net] no conecto: %s\n", cfg.lastFail.c_str());
    startPortal();
  }
}

void loop() {
  if (netMode == NET_PORTAL) dns.processNextRequest();

  // Prueba de red pedida desde la web (con el AP vivo si estamos en portal).
  if (test == WT_PENDING) {
    test = WT_RUNNING;
    bool keepAp = (netMode == NET_PORTAL);
    if (tryConnect(keepAp)) {
      test = WT_OK;
      testMsg = "Conectado a \"" + cfg.ssid + "\" con IP " + WiFi.localIP().toString() + ". Reiniciando...";
      restartAt = millis() + 6000;
    } else {
      test = WT_FAIL;
      testMsg = cfg.lastFail;
      if (keepAp) { WiFi.mode(WIFI_AP_STA); WiFi.softAP(AP_SSID); }
    }
  }
  if (restartAt && (int32_t)(millis() - restartAt) >= 0) ESP.restart();   // v4: seguro al desbordar millis()

  // v4: en portal con una red guardada, reintentar cada 60 s. Caso tipico: tras
  // un corte de luz la placa arranca en segundos y el router tarda minutos; antes
  // se quedaba en el portal hasta reiniciarla a mano.
  static uint32_t lastPortalTry = 0;
  if (netMode == NET_PORTAL && test == WT_IDLE && cfg.ssid.length() && millis() - lastPortalTry > 60000) {
    lastPortalTry = millis();
    Serial.printf("[net] reintentando \"%s\"...\n", cfg.ssid.c_str());
    if (tryConnect(true)) {
      Serial.println("[net] conectado: reinicio para salir del portal");
      restartAt = millis() + 1500;
    } else {
      WiFi.mode(WIFI_AP_STA);
      WiFi.softAP(AP_SSID);
    }
  }

  // Reconexion en marcha (cada 15 s como mucho).
  if (netMode == NET_CONNECTED && WiFi.status() != WL_CONNECTED && test == WT_IDLE) {
    if (millis() - lastReconnect > 15000) {
      lastReconnect = millis();
      Serial.println("[net] WiFi caido, reconectando...");
      if (tryConnect(false)) { Serial.printf("[net] restablecido, IP %s\n", WiFi.localIP().toString().c_str()); startMdns(); }
    }
  }

  if (netMode == NET_CONNECTED && WiFi.status() == WL_CONNECTED) {
    mqttEnsure();
    if (mqtt && mqtt->connected()) { static uint32_t p = 0; if (millis() - p > 60000) { p = millis(); mqtt->ping(); } }
  }
}

NetMode mode() { return netMode; }
bool connected() { return WiFi.status() == WL_CONNECTED; }
String ip() { return connected() ? WiFi.localIP().toString() : (netMode == NET_PORTAL ? WiFi.softAPIP().toString() : ""); }
int rssi() { return connected() ? WiFi.RSSI() : 0; }
int signalPct() {
  if (!connected()) return 0;
  int r = WiFi.RSSI();
  return constrain(2 * (r + 100), 0, 100);      // -100 dBm = 0 %, -50 dBm = 100 %
}
String lastFail() { return cfg.lastFail; }

void startScan() {
  if (scanning) return;
  WiFi.scanNetworks(true, true);                 // asincrono, incluye ocultas
  scanning = true;
}

bool scanToJson(JsonArray a) {
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) return false;
  if (n == WIFI_SCAN_FAILED) { scanning = false; return true; }
  scanning = false;
  for (int i = 0; i < n; i++) {
    if (WiFi.SSID(i).length() == 0) continue;
    // deduplica SSID repetidos (repetidores): se queda con el mas fuerte
    bool dup = false;
    for (JsonObject o : a) if (o["ssid"] == WiFi.SSID(i)) { dup = true; if (WiFi.RSSI(i) > (int)o["rssi"]) { o["rssi"] = WiFi.RSSI(i); o["pct"] = constrain(2 * (WiFi.RSSI(i) + 100), 0, 100); } break; }
    if (dup) continue;
    JsonObject o = a.add<JsonObject>();
    o["ssid"] = WiFi.SSID(i);
    o["rssi"] = WiFi.RSSI(i);
    o["pct"]  = constrain(2 * (WiFi.RSSI(i) + 100), 0, 100);
    o["chan"] = WiFi.channel(i);
    wifi_auth_mode_t e = WiFi.encryptionType(i);
    o["sec"] = e == WIFI_AUTH_OPEN ? "abierta" : e == WIFI_AUTH_WEP ? "WEP" :
               e == WIFI_AUTH_WPA_PSK ? "WPA" : e == WIFI_AUTH_WPA2_PSK ? "WPA2" :
               e == WIFI_AUTH_WPA_WPA2_PSK ? "WPA/WPA2" : e == WIFI_AUTH_WPA3_PSK ? "WPA3" :
               e == WIFI_AUTH_WPA2_WPA3_PSK ? "WPA2/WPA3" : "WPA2";
    o["actual"] = (connected() && WiFi.SSID(i) == WiFi.SSID());
  }
  WiFi.scanDelete();
  return true;
}

void requestConnect(const String &ssid, const String &pass) {
  cfg.ssid = ssid; cfg.ssid.trim();
  if (pass.length()) { cfg.pass = pass; cfg.pass.trim(); }
  Settings::save();
  test = WT_PENDING;
  testMsg = "Probando la red \"" + cfg.ssid + "\"...";
}

WifiTest testState() { return test; }
String testMessage() { return testMsg; }

void disconnect() {
  cfg.ssid = ""; cfg.pass = "";
  Settings::save();
  Settings::saveLastFail("");
  restartAt = millis() + 1500;                   // reinicia y arranca en portal
}

bool witTest(String &detalle) {
  if (cfg.witToken.length() == 0) { detalle = "No hay token configurado en Ajustes > wit.ai"; return false; }
  if (!connected()) { detalle = "Sin conexion WiFi"; return false; }
  WiFiClientSecure c; c.setInsecure(); c.setTimeout(15);
  HTTPClient h; h.setTimeout(15000);
  if (!h.begin(c, "api.wit.ai", 443, "/message?v=20240401&q=hola", true)) { detalle = "No se pudo iniciar HTTPS con api.wit.ai"; return false; }
  h.addHeader("Authorization", "Bearer " + cfg.witToken);
  int code = h.GET();
  String body = h.getString();
  h.end();
  c.stop();
  if (code == 200) { detalle = "wit.ai responde correctamente (200 OK)"; return true; }
  if (code == 401) { detalle = "Token rechazado (401): copia el Server Access Token"; return false; }
  if (code < 0)    { detalle = "Sin respuesta de wit.ai (Error " + String(code) + ": " + h.errorToString(code) + ")"; return false; }
  detalle = "HTTP " + String(code) + ": " + body.substring(0, 80);
  return false;
}

void mqttPublishDevice(const char *name, bool on, int nivel) {
  if (!mqtt || !mqtt->connected()) return;
  String slug;
  for (const char *p = name; *p; p++) { char c = tolower(*p); slug += (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ? c : '-'; }
  String topic = cfg.aioUser + "/feeds/" + slug;
  Adafruit_MQTT_Publish pub(mqtt, topic.c_str());
  pub.publish((int32_t)(on ? nivel : 0));
}

bool mqttConnected() { return mqtt && mqtt->connected(); }

} // namespace Net
