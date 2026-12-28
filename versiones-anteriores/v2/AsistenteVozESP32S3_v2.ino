/*
 * ============================================================================
 *  Asistente de Voz Smart Home - ESP32-S3  (v2)
 * ----------------------------------------------------------------------------
 *  Voz -> wit.ai -> texto -> motor de comandos -> dispositivo (GPIO/PWM)
 *  Interfaz web moderna alojada en la placa: http://vozagente.local
 *
 *  Modulos:
 *    settings.*        credenciales y ajustes (NVS)
 *    net.*             WiFi, portal AP, mDNS, prueba wit.ai, MQTT opcional
 *    voice.*           microfono I2S + VAD + wit.ai (tarea FreeRTOS, core 0)
 *    devices.*         dispositivos genericos, GPIO/PWM, LittleFS
 *    command_engine.*  texto -> intencion -> dispositivo -> capacidad -> accion
 *    api.*             servidor HTTP + API REST
 *    web_ui.h          interfaz (generada desde web/index.html con tools/build_web.py)
 *
 *  Placa: ESP32-S3 con PSRAM. Compilar con:
 *    USB CDC On Boot = Disabled, PSRAM = OPI, Partition = Minimal SPIFFS (1.9MB APP)
 *  Ver README.md.
 * ============================================================================
 */

#include "config.h"
#include "settings.h"
#include "net.h"
#include "voice.h"
#include "devices.h"
#include "command_engine.h"
#include "api.h"

void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.printf("\n=== %s v%s ===\n", FW_NAME, FW_VERSION);

  Settings::load();
  Devices::begin();                       // LittleFS + restaura dispositivos y estados
  Voice::begin();                         // I2S + tarea de voz (arranca en OFF)
  Net::begin();                           // conecta o abre el portal
  Api::begin();

  bool listo = Net::connected() && cfg.witToken.length() > 0;
  Voice::setEnabled(listo);
  if (Net::connected()) {
    Serial.printf("Web: http://%s  |  http://%s.local\n", Net::ip().c_str(), HOSTNAME);
    if (!listo) Serial.println("Falta el token de wit.ai: configuralo en Ajustes > wit.ai");
    else Serial.printf("Listo. Di \"%s\" + tu orden. ('m' = test de microfono, 'c' = recalibrar)\n", cfg.wakeWord.c_str());
  }
}

void loop() {
  Api::loop();
  Net::loop();
  Devices::loop();
  delay(1);                               // cede CPU a WiFi/lwIP y a la tarea de voz

  // Texto listo de la tarea de voz -> motor de comandos (siempre en este hilo).
  String texto; bool manual;
  if (Voice::popText(texto, manual)) {
    CmdResult r = CommandEngine::run(texto, "voz");
    Voice::setResult(r.ok);
    if (r.ok && r.devId) {
      Device *d = Devices::byId(r.devId);
      if (d) {
        int nivel = (d->caps & CAP_BRIGHTNESS) ? d->brightness : (d->caps & CAP_POSITION) ? d->position : (d->caps & CAP_SPEED) ? d->speed : 100;
        Net::mqttPublishDevice(d->name, d->on, nivel);
      }
    }
  }

  // Habilita/deshabilita la escucha segun haya red y token.
  static uint32_t chk = 0;
  if (millis() - chk > 2000) {
    chk = millis();
    Voice::setEnabled(Net::connected() && cfg.witToken.length() > 0);
  }

  // Atajos por el monitor serie.
  if (Serial.available()) {
    char c = Serial.read();
    if (c == 'm' || c == 'M') Voice::requestMicTest();
    else if (c == 'c' || c == 'C') Voice::recalibrate();
    else if (c == 'r' || c == 'R') ESP.restart();
  }
}
