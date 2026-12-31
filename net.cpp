// ============================================================================
//  net.cpp
// ============================================================================
#include "net.h"
#include "config.h"
#include "devices.h"
#include "settings.h"
#include "src/net/Tls.h"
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

// Conexion por pasos (v3.3/v4.1): cada paso dura milisegundos, asi Net::loop()
// nunca congela la pantalla ni la cola de ordenes. Antes tryConnect() bloqueaba
// loop() hasta ~48 s (escaneo + 3 intentos de 15 s) cada vez que caia el WiFi.
enum class Paso : uint8_t { LIBRE, ESCANEO, PAUSA, ESPERA };
enum class Origen : uint8_t { ARRANQUE, PRUEBA, RECONEXION, PORTAL };
struct Intento {
  Paso     paso = Paso::LIBRE;
  Origen   origen = Origen::ARRANQUE;
  String   ssid, pass;          // la PRUEBA usa credenciales candidatas: se guardan solo si conecta
  bool     keepAp = false;
  uint8_t  numero = 0;
  uint32_t t0 = 0;
  int32_t  canal = 0;
  uint8_t  bssid[6] = {0};
} job;
bool resultadoOk = false;     // ultimo intento terminado: true = conecto

WiFiClientSecure      mqttClient;      // v5: TLS (8883); antes WiFiClient en claro (1883)
Adafruit_MQTT_Client *mqtt = nullptr;
uint32_t              mqttLastTry = 0;

// v5: Devices avisa de cada cambio; aqui se juntan y se publican como mucho
// una vez por segundo (un deslizador no manda 50 mensajes a Adafruit IO).
uint32_t pendientes[8] = {0};          // un bit por id de dispositivo (1..255)
uint32_t ultimaPublicacion = 0;
uint32_t portalSinNadieDesde = 0;

void alCambiar(const Device &d) { pendientes[d.id >> 5] |= 1u << (d.id & 31); }

void publicarDispositivo(const Device &d);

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

// v5 (A7): el portal tiene clave WPA2 propia de cada placa (se ve en la
// pantalla, en el QR). Antes era una red abierta: cualquiera cerca entraba.
void abrirAp() { WiFi.softAP(AP_SSID, cfg.apPass.c_str()); }

void startPortal() {
  netMode = NET_PORTAL;
  WiFi.mode(WIFI_AP_STA);
  abrirAp();
  portalSinNadieDesde = millis();
  dns.start(53, "*", WiFi.softAPIP());
  Serial.printf("[net] PORTAL: conectate a \"%s\" (la clave esta en la pantalla) y abre http://%s\n", AP_SSID,
                WiFi.softAPIP().toString().c_str());
  if (cfg.lastFail.length()) Serial.printf("[net] ultimo fallo: %s\n", cfg.lastFail.c_str());
}

void startMdns() {
  if (MDNS.begin(HOSTNAME)) { MDNS.addService("http", "tcp", 80); Serial.printf("[net] http://%s.local\n", HOSTNAME); }
}

// lastFail va a NVS: solo se escribe si cambia (al reconectar cada 15 s con el
// router apagado se repetiria el mismo texto y gastaria flash sin motivo).
void setLastFail(const String &msg) {
  if (msg != cfg.lastFail) Settings::saveLastFail(msg);
}

void terminar(bool ok, const String &fallo) {
  job.paso = Paso::LIBRE;
  resultadoOk = ok;
  if (ok) setLastFail("");
  else {
    setLastFail(fallo);
    // Solo si se llego a intentar unirse: si la red ni aparecio en el escaneo,
    // la conexion actual sigue intacta y no hay que cortarla.
    if (job.numero > 0) WiFi.disconnect(false, true);
    if (job.keepAp) { WiFi.mode(WIFI_AP_STA); abrirAp(); }
  }
}

// Empieza a conectar sin esperar. keepAp = true mantiene el AP (portal).
void empezar(Origen origen, String ssid, String pass, bool keepAp) {   // por valor: pueden venir de job
  if (job.paso == Paso::ESCANEO) WiFi.scanDelete();
  job = Intento();
  job.origen = origen;
  job.ssid = ssid;
  job.pass = pass;
  job.keepAp = keepAp;
  if (ssid.length() == 0) { terminar(false, "No hay red configurada"); return; }
  if (scanning) { WiFi.scanDelete(); scanning = false; }   // la web pidio otro escaneo: el nuestro manda
  WiFi.persistent(false);
  WiFi.mode(keepAp ? WIFI_AP_STA : WIFI_STA);
  WiFi.setHostname(HOSTNAME);
  WiFi.setSleep(false);
  WiFi.setAutoReconnect(true);
  WiFi.setMinSecurity(WIFI_AUTH_WPA_PSK);
  WiFi.scanNetworks(true, true);                 // asincrono, incluye ocultas
  job.paso = Paso::ESCANEO;
}

// Un paso de la conexion. Devuelve true cuando el intento ha terminado.
bool avanzar() {
  switch (job.paso) {
    case Paso::LIBRE:
      return true;

    case Paso::ESCANEO: {
      const int n = WiFi.scanComplete();
      if (n == WIFI_SCAN_RUNNING) return false;
      int idx = -1;
      for (int i = 0; i < n; i++)
        if (WiFi.SSID(i) == job.ssid && (idx < 0 || WiFi.RSSI(i) > WiFi.RSSI(idx))) idx = i;
      if (idx < 0) {
        WiFi.scanDelete();
        terminar(false, "No se encontro la red \"" + job.ssid + "\" (el ESP32 solo usa 2.4 GHz)");
        return true;
      }
      job.canal = WiFi.channel(idx);
      memcpy(job.bssid, WiFi.BSSID(idx), 6);
      Serial.printf("[net] \"%s\" canal %d, %d dBm\n", job.ssid.c_str(), (int)job.canal, WiFi.RSSI(idx));
      WiFi.scanDelete();
      job.numero = 1;
      lastReason = 0;
      WiFi.disconnect(false, true);
      job.t0 = millis();
      job.paso = Paso::PAUSA;
      return false;
    }

    case Paso::PAUSA:                              // 200 ms tras disconnect, sin delay()
      if (millis() - job.t0 < 200) return false;
      WiFi.begin(job.ssid.c_str(), job.pass.c_str(), job.canal, job.bssid, true);
      job.t0 = millis();
      job.paso = Paso::ESPERA;
      return false;

    case Paso::ESPERA: {
      if (WiFi.status() == WL_CONNECTED) { terminar(true, ""); return true; }
      if (millis() - job.t0 < WIFI_CONNECT_TIMEOUT_MS) return false;
      Serial.printf("[net] intento %u fallo (%d: %s)\n", job.numero, lastReason, reasonText(lastReason).c_str());
      const bool clave = lastReason == WIFI_REASON_AUTH_FAIL || lastReason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT;
      if (clave || job.numero >= CONNECT_ATTEMPTS) {
        terminar(false, reasonText(lastReason) + " [codigo " + String(lastReason) + "]");
        return true;
      }
      job.numero++;
      lastReason = 0;
      WiFi.disconnect(false, true);
      job.t0 = millis();
      job.paso = Paso::PAUSA;
      return false;
    }
  }
  return true;
}

// Al terminar un intento lanzado desde loop(): que hacer con el resultado.
void alTerminar() {
  switch (job.origen) {
    case Origen::PRUEBA:
      if (resultadoOk) {
        cfg.ssid = job.ssid;                       // ahora si: la red funciona, se guarda
        cfg.pass = job.pass;
        Settings::save();
        test = WT_OK;
        if (netMode == NET_PORTAL) {
          testMsg = "Conectado a \"" + cfg.ssid + "\" con IP " + WiFi.localIP().toString() + ". Reiniciando...";
          restartAt = millis() + 6000;
        } else {
          testMsg = "Conectado a \"" + cfg.ssid + "\" con IP " + WiFi.localIP().toString();
          netMode = NET_CONNECTED;
          startMdns();
        }
      } else {
        test = WT_FAIL;                            // cfg intacto: la red anterior sigue guardada
        testMsg = cfg.lastFail;
        lastReconnect = millis() - 16000;          // volver a la red buena ya, sin esperar 15 s
      }
      break;
    case Origen::PORTAL:
      if (resultadoOk) {
        Serial.println("[net] conectado: reinicio para salir del portal");
        restartAt = millis() + 1500;
      }
      break;
    case Origen::RECONEXION:
      if (resultadoOk) { Serial.printf("[net] restablecido, IP %s\n", WiFi.localIP().toString().c_str()); startMdns(); }
      break;
    case Origen::ARRANQUE:   // v5 (M5): el arranque ya no espera a la red
      if (resultadoOk) {
        netMode = NET_CONNECTED;
        Serial.printf("[net] WiFi OK  IP %s\n", WiFi.localIP().toString().c_str());
        startMdns();
      } else {
        Serial.printf("[net] no conecto: %s\n", cfg.lastFail.c_str());
        startPortal();
      }
      break;
  }
}

void mqttEnsure() {
  if (cfg.aioUser.length() == 0 || cfg.aioKey.length() == 0) return;
  if (!tls::horaValida()) return;                // sin hora no se puede validar el certificado
  if (!mqtt) {
    tls::configurar(mqttClient);
    mqttClient.setTimeout(8);                    // dentro de loop(): por debajo del watchdog
    mqtt = new Adafruit_MQTT_Client(&mqttClient, AIO_SERVER, AIO_SERVERPORT, cfg.aioUser.c_str(), cfg.aioKey.c_str());
  }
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
  Devices::onChange(alCambiar);
  // v5 (M5): sin esperar. Antes el arranque se quedaba hasta ~48 s con la
  // pantalla parada si el router no respondia; ahora sigue loop() y
  // alTerminar() abre el portal si no conecta.
  empezar(Origen::ARRANQUE, cfg.ssid, cfg.pass, false);
  if (job.paso == Paso::LIBRE) alTerminar();     // sin red guardada: portal ya
}

void loop() {
  if (netMode == NET_PORTAL) dns.processNextRequest();

  // Intento en curso: un paso y fuera.
  if (job.paso != Paso::LIBRE) {
    if (avanzar()) alTerminar();
  }

  // Prueba de red pedida desde la web o la pantalla (con el AP vivo si estamos
  // en portal). Si habia una reconexion en marcha, la prueba la sustituye.
  if (test == WT_PENDING) {
    test = WT_RUNNING;
    empezar(Origen::PRUEBA, job.ssid, job.pass, netMode == NET_PORTAL);
    if (job.paso == Paso::LIBRE) alTerminar();     // fallo inmediato (sin nombre de red)
  }
  if (restartAt && (int32_t)(millis() - restartAt) >= 0) ESP.restart();   // seguro al desbordar millis()

  // En portal con una red guardada, reintentar cada 60 s. Caso tipico: tras un
  // corte de luz la placa arranca en segundos y el router tarda minutos.
  static uint32_t lastPortalTry = 0;
  if (netMode == NET_PORTAL && job.paso == Paso::LIBRE && test != WT_RUNNING && !restartAt &&
      cfg.ssid.length() && millis() - lastPortalTry > 60000) {
    lastPortalTry = millis();
    Serial.printf("[net] reintentando \"%s\"...\n", cfg.ssid.c_str());
    empezar(Origen::PORTAL, cfg.ssid, cfg.pass, true);
  }

  // Reconexion en marcha (cada 15 s como mucho). Tras una prueba fallida
  // tambien: antes se exigia test == WT_IDLE y nunca volvia a la red buena.
  if (netMode == NET_CONNECTED && WiFi.status() != WL_CONNECTED && job.paso == Paso::LIBRE &&
      test != WT_RUNNING && millis() - lastReconnect > 15000) {
    lastReconnect = millis();
    Serial.println("[net] WiFi caido, reconectando...");
    empezar(Origen::RECONEXION, cfg.ssid, cfg.pass, false);
  }

  // Portal abierto por una caida (hay red guardada) y nadie conectado en 10 min:
  // se apaga el AP y se sigue reintentando la red de casa por STA.
  if (netMode == NET_PORTAL && cfg.ssid.length()) {
    if (WiFi.softAPgetStationNum() > 0) portalSinNadieDesde = millis();
    else if (portalSinNadieDesde && millis() - portalSinNadieDesde > PORTAL_CIERRE_MS && job.paso == Paso::LIBRE) {
      Serial.println("[net] portal sin uso 10 min: se cierra (sigue probando la red de casa)");
      dns.stop();
      WiFi.softAPdisconnect(true);
      WiFi.mode(WIFI_STA);
      netMode = NET_CONNECTED;                   // la reconexion de abajo se encarga
      portalSinNadieDesde = 0;
    }
  }

  if (netMode == NET_CONNECTED && WiFi.status() == WL_CONNECTED) {
    mqttEnsure();
    if (mqtt && mqtt->connected()) { static uint32_t p = 0; if (millis() - p > 60000) { p = millis(); mqtt->ping(); } }
  }
  if (millis() - ultimaPublicacion >= 1000) {
    ultimaPublicacion = millis();
    for (int w = 0; w < 8; w++) {
      while (pendientes[w]) {
        const int b = __builtin_ctz(pendientes[w]);
        pendientes[w] &= pendientes[w] - 1;
        if (const Device *d = Devices::byId((uint8_t)(w * 32 + b))) publicarDispositivo(*d);
      }
    }
  }
}

} // namespace Net

namespace {
// El nivel publicado es el real (brillo, posicion o velocidad); 100 si solo
// enciende y apaga, 0 apagado. Antes las rutinas publicaban siempre 100.
void publicarDispositivo(const Device &d) {
  if (!mqtt || !mqtt->connected()) return;
  const int v = Devices::level(d);
  String slug;
  for (const char *p = d.name; *p; p++) { char c = tolower(*p); slug += (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ? c : '-'; }
  String topic = cfg.aioUser + "/feeds/" + slug;
  Adafruit_MQTT_Publish pub(mqtt, topic.c_str());
  pub.publish((int32_t)(d.on ? (v >= 0 ? v : 100) : 0));
}
}  // namespace

namespace Net {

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
  if (scanning || job.paso != Paso::LIBRE) return;   // conectando: el escaneo es nuestro
  WiFi.scanNetworks(true, true);                 // asincrono, incluye ocultas
  scanning = true;
}

bool scanToJson(JsonArray a) {
  if (job.paso != Paso::LIBRE) return false;        // aun conectando: "escaneando"
  if (!scanning) return true;                       // nadie pidio escaneo: lista vacia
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

// Las credenciales son CANDIDATAS: no se guardan hasta que conectan. Antes se
// guardaban primero y una clave mal escrita borraba la red que funcionaba.
void requestConnect(const String &ssid, const String &pass) {
  String s = ssid; s.trim();
  String p = pass; p.trim();
  if (p.length() == 0 && s == cfg.ssid) p = cfg.pass;   // misma red sin clave: la guardada
  if (job.paso == Paso::ESCANEO) WiFi.scanDelete();
  job.paso = Paso::LIBRE;                         // cancela una reconexion en curso
  job.ssid = s;
  job.pass = p;
  test = WT_PENDING;
  testMsg = "Probando la red \"" + s + "\"...";
}

WifiTest testState() { return test; }
String testMessage() { return testMsg; }
bool busy() { return job.paso != Paso::LIBRE || test == WT_PENDING; }
String ssid() { return connected() ? WiFi.SSID() : cfg.ssid; }

void disconnect() {
  cfg.ssid = ""; cfg.pass = "";
  Settings::save();
  Settings::saveLastFail("");
  restartAt = millis() + 1500;                   // reinicia y arranca en portal
}

bool witTest(String &detalle) {
  if (cfg.witToken.length() == 0) { detalle = "No hay token configurado en Ajustes > wit.ai"; return false; }
  if (!connected()) { detalle = "Sin conexion WiFi"; return false; }
  if (!tls::horaValida()) { detalle = "La placa aun no tiene hora (NTP): espera unos segundos"; return false; }
  WiFiClientSecure c; tls::configurar(c); c.setTimeout(8);   // dentro de loop(): por debajo del watchdog
  HTTPClient h; h.setTimeout(8000);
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

bool mqttConnected() { return mqtt && mqtt->connected(); }

} // namespace Net
