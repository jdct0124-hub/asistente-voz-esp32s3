#include "Rutinas.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <LittleFS.h>
#include <string.h>
#include <time.h>

#include "../../command_engine.h"
#include "../../net.h"
#include "../app/Clock.h"
#include "../chat/Conversation.h"

namespace rutinas {

namespace {

constexpr char kArchivo[] = "/rutinas.json";

Rutina   s_r[kMax];
int      s_n = 0;
uint32_t s_rev = 1;
uint32_t s_ultimoMinuto = 0xFFFFFFFF;   /* dia del anio * 1440 + minuto ya revisado */
uint32_t s_check = 0;

bool escribir() {
    JsonDocument doc;
    JsonArray a = doc.to<JsonArray>();
    for (int i = 0; i < s_n; i++) {
        const Rutina& r = s_r[i];
        JsonObject o = a.add<JsonObject>();
        o["nombre"] = r.nombre;
        o["activa"] = r.activa;
        o["conHora"] = r.conHora;
        o["hora"] = r.hora;
        o["minuto"] = r.minuto;
        o["dias"] = r.dias;
        JsonArray acc = o["acciones"].to<JsonArray>();
        for (int k = 0; k < r.n; k++) acc.add(r.acciones[k]);
    }
    /* escritura atomica: .tmp y luego rename (como devices.json) */
    const String tmp = String(kArchivo) + ".tmp";
    File f = LittleFS.open(tmp, "w");
    if (!f) {
        Serial.println("[rutinas] no se pudo escribir");
        return false;
    }
    const size_t n = serializeJson(doc, f);
    f.close();
    if (n == 0) return false;
    LittleFS.remove(kArchivo);
    return LittleFS.rename(tmp, kArchivo);
}

void publicar(const CmdResult& r) {
    /* como Conversation: el estado del dispositivo tocado, por MQTT si lo hay */
    if (!r.ok || r.dispositivo.length() == 0 || r.dispositivo == "todos") return;
    Net::mqttPublishDevice(r.dispositivo.c_str(), r.intencion != "apagar", 100);
}

}  // namespace

void begin() {
    s_n = 0;
    File f = LittleFS.open(kArchivo, "r");
    if (!f) {
        Serial.println("[rutinas] sin rutinas.json (ninguna creada)");
        return;
    }
    JsonDocument doc;
    const DeserializationError e = deserializeJson(doc, f);
    f.close();
    if (e) {
        Serial.printf("[rutinas] rutinas.json ilegible (%s): se ignora\n", e.c_str());
        return;
    }
    for (JsonObject o : doc.as<JsonArray>()) {
        if (s_n >= kMax) break;
        Rutina r;
        strlcpy(r.nombre, o["nombre"] | "", sizeof r.nombre);
        r.activa = o["activa"] | true;
        r.conHora = o["conHora"] | false;
        r.hora = (uint8_t)(int)(o["hora"] | 7);
        r.minuto = (uint8_t)(int)(o["minuto"] | 0);
        r.dias = (uint8_t)(int)(o["dias"] | (int)kTodosLosDias);
        for (JsonVariant v : o["acciones"].as<JsonArray>()) agregarAccion(r, v | "");
        sanitize(r);
        if (r.nombre[0]) s_r[s_n++] = r;
    }
    Serial.printf("[rutinas] %d cargadas\n", s_n);
}

void loop() {
    if (millis() - s_check < 1000) return;
    s_check = millis();
    struct tm t;
    if (!appClock::localTime(t)) return;   /* sin hora de NTP no se programa nada */
    const uint16_t minuto = (uint16_t)(t.tm_hour * 60 + t.tm_min);
    const uint32_t clave = (uint32_t)t.tm_yday * 1440u + minuto;
    if (clave == s_ultimoMinuto) return;
    s_ultimoMinuto = clave;
    for (int i = 0; i < s_n; i++)
        if (tocaAhora(s_r[i], t.tm_wday, minuto)) conversation::addSystem(ejecutar(i, "a su hora").resumen);
}

int count() { return s_n; }

const Rutina& get(int i) {
    static const Rutina vacia;
    return i >= 0 && i < s_n ? s_r[i] : vacia;
}

bool guardar(int i, const Rutina& r) {
    if (i < 0 || i > s_n || (i == s_n && s_n >= kMax)) return false;
    Rutina d = r;
    sanitize(d);
    if (!d.nombre[0]) return false;
    s_r[i] = d;
    if (i == s_n) s_n++;
    s_rev++;
    return escribir();
}

bool borrar(int i) {
    if (i < 0 || i >= s_n) return false;
    for (int k = i; k + 1 < s_n; k++) s_r[k] = s_r[k + 1];
    s_n--;
    s_rev++;
    return escribir();
}

bool setActiva(int i, bool on) {
    if (i < 0 || i >= s_n) return false;
    s_r[i].activa = on;
    s_rev++;
    return escribir();
}

uint32_t revision() { return s_rev; }

Resultado ejecutar(int i, const char* motivo) {
    Resultado out;
    if (i < 0 || i >= s_n) return out;
    const Rutina& r = s_r[i];
    out.total = r.n;
    for (int k = 0; k < r.n; k++) {
        const CmdResult c = CommandEngine::run(String(r.acciones[k]), "rutina");
        publicar(c);
        if (c.ok) out.hechas++;
        else Serial.printf("[rutinas] \"%s\": %s\n", r.acciones[k], c.mensaje.c_str());
    }
    snprintf(out.resumen, sizeof out.resumen, "%s Rutina \xC2\xAB%s\xC2\xBB (%s): %d de %d \xC3\xB3rdenes",
             out.hechas == out.total ? "\xE2\x9C\x93" : "\xE2\x9C\x97", r.nombre, motivo, out.hechas, out.total);
    Serial.printf("[rutinas] %s\n", out.resumen);
    s_rev++;
    return out;
}

bool porVoz(const char* frase, Resultado& out) {
    for (int i = 0; i < s_n; i++) {
        if (!coincide(s_r[i], frase)) continue;
        out = ejecutar(i, "por voz");
        return true;
    }
    return false;
}

}  // namespace rutinas
