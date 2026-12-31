// ============================================================================
//  net.h - WiFi (STA + portal AP), mDNS, prueba de wit.ai y MQTT opcional
// ============================================================================
#pragma once
#include <Arduino.h>
#include <ArduinoJson.h>

enum NetMode : uint8_t { NET_BOOT, NET_PORTAL, NET_CONNECTED };
enum WifiTest : uint8_t { WT_IDLE, WT_PENDING, WT_RUNNING, WT_OK, WT_FAIL };

namespace Net {
  void begin();                         // intenta conectar; si falla abre el portal
  void loop();                          // DNS del portal, reconexion, MQTT, prueba diferida

  NetMode  mode();
  bool     connected();
  String   ip();
  int      rssi();                      // dBm (0 si no conectado)
  int      signalPct();                 // 0-100
  String   lastFail();

  // Escaneo NO bloqueante: startScan() y luego scanToJson() devuelve false
  // hasta que termina.
  void startScan();
  bool scanToJson(JsonArray a);         // true cuando hay resultados

  // Guarda credenciales y lanza una prueba en segundo plano (sin apagar el AP).
  void requestConnect(const String &ssid, const String &pass);
  WifiTest testState();
  bool     busy();                      // hay un intento de conexion en marcha
  String   ssid();                      // red actual (o la guardada si no hay conexion)
  String   testMessage();
  void     disconnect();                // olvida la red y abre el portal

  // wit.ai
  bool witTest(String &detalle);        // GET /message con el token actual

  // MQTT (Adafruit IO, TLS), opcional: publica el estado de los dispositivos
  // si hay cuenta. Lo dispara Devices::onChange, nadie mas tiene que llamarlo.
  bool mqttConnected();
}
