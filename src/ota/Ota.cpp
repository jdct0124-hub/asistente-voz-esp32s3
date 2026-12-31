#include "Ota.h"

#include <Arduino.h>
#include <HTTPClient.h>
#include <NetworkClientSecure.h>
#include <Update.h>
#include <esp_ota_ops.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <mbedtls/pk.h>
#include <mbedtls/sha256.h>
#include <string.h>

#include "../../config.h"
#include "../net/Tls.h"
#include "ClavePublica.h"
#include "Paquete.h"

/* Arduino valida la imagen nueva nada mas arrancar salvo que esto diga que
 * lo hara la aplicacion (esp32-hal-misc.c, core 3.x). Aqui se valida tras
 * OTA_VALIDAR_MS funcionando: si antes hay un panic, vuelve la anterior. */
extern "C" bool verifyRollbackLater() { return true; }

namespace ota {

namespace {

portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
Estado       s_estado;
Cabecera     s_cab;
uint8_t      s_buf[kCabecera];
size_t       s_enBuf = 0;
bool         s_forzar = false;
mbedtls_sha256_context s_sha;
bool         s_shaIniciado = false;
bool         s_pendiente = false;
uint32_t     s_reiniciarEn = 0;
char         s_url[200];

void fijar(Fase f, const char* msg) {
    portENTER_CRITICAL(&s_mux);
    s_estado.fase = f;
    strlcpy(s_estado.msg, msg, sizeof s_estado.msg);
    portEXIT_CRITICAL(&s_mux);
    Serial.printf("[ota] %s\n", msg);
}

bool firmaValida(const uint8_t hash[32]) {
    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    bool ok = mbedtls_pk_parse_public_key(&pk, (const unsigned char*)kClavePublicaPem,
                                          strlen(kClavePublicaPem) + 1) == 0;
    uint8_t der[kFirmaDerMax];
    const size_t n = firmaDer(s_cab.firma, der);
    ok = ok && mbedtls_pk_verify(&pk, MBEDTLS_MD_SHA256, hash, 32, der, n) == 0;
    mbedtls_pk_free(&pk);
    return ok;
}

/* Los primeros kCabecera bytes: se validan antes de tocar la flash. */
bool procesarCabecera() {
    Error e = leerCabecera(s_buf, sizeof s_buf, CON_LLM, s_cab);
    if (e == Error::NINGUNO) e = comprobarVersion(s_cab.version, FW_VERSION, s_forzar);
    if (e != Error::NINGUNO) {
        abortar(textoError(e));
        return false;
    }
    if (!Update.begin(s_cab.bytes, U_FLASH)) {
        abortar(Update.errorString());
        return false;
    }
    mbedtls_sha256_init(&s_sha);
    mbedtls_sha256_starts(&s_sha, 0);
    s_shaIniciado = true;
    portENTER_CRITICAL(&s_mux);
    s_estado.total = s_cab.bytes;
    strlcpy(s_estado.version, s_cab.version, sizeof s_estado.version);
    portEXIT_CRITICAL(&s_mux);
    Serial.printf("[ota] paquete v%s, %u bytes\n", s_cab.version, (unsigned)s_cab.bytes);
    return true;
}

void tareaUrl(void*) {
    NetworkClientSecure cli;
    tls::configurar(cli);
    HTTPClient http;
    http.setTimeout(15000);
    bool ok = http.begin(cli, s_url);
    const int code = ok ? http.GET() : -1;
    if (code != 200) {
        char m[64];
        snprintf(m, sizeof m, "descarga fallida (HTTP %d)", code);
        abortar(m);
    } else {
        NetworkClient* s = http.getStreamPtr();
        uint8_t trozo[1024];
        uint32_t ultimo = millis();
        while (estado().fase == Fase::RECIBIENDO && millis() - ultimo < 20000) {
            const int n = s->available() ? s->readBytes(trozo, sizeof trozo) : 0;
            if (n > 0) {
                ultimo = millis();
                if (!recibir(trozo, (size_t)n)) break;
                if (estado().hechos >= s_cab.bytes && s_cab.bytes) {
                    terminar();
                    break;
                }
            } else if (!s->connected()) {
                break;
            } else {
                vTaskDelay(pdMS_TO_TICKS(5));
            }
        }
        if (estado().fase == Fase::RECIBIENDO) abortar("la descarga se corto");
    }
    http.end();
    vTaskDelete(nullptr);
}

}  // namespace

void begin() {
    const esp_partition_t* run = esp_ota_get_running_partition();
    esp_ota_img_states_t st;
    s_pendiente = run && esp_ota_get_state_partition(run, &st) == ESP_OK && st == ESP_OTA_IMG_PENDING_VERIFY;
    if (s_pendiente) Serial.printf("[ota] imagen nueva en %s: se valida a los %u s\n", run->label, OTA_VALIDAR_MS / 1000);
}

void loop() {
    if (s_pendiente && millis() > OTA_VALIDAR_MS) {
        s_pendiente = false;
        const bool ok = esp_ota_mark_app_valid_cancel_rollback() == ESP_OK;
        Serial.printf("[ota] imagen nueva %s\n", ok ? "validada" : "NO se pudo validar");
    }
    if (s_reiniciarEn && (int32_t)(millis() - s_reiniciarEn) >= 0) ESP.restart();
}

bool disponible() { return kClavePublicaPem[0] != '\0'; }

bool pendienteDeValidar() { return s_pendiente; }

bool empezar(bool forzar) {
    if (!disponible()) {
        fijar(Fase::ERROR, "sin clave publica: genera una con tools/firmar_ota.py");
        return false;
    }
    if (estado().fase == Fase::RECIBIENDO) return false;
    portENTER_CRITICAL(&s_mux);
    s_estado = Estado{};
    s_estado.fase = Fase::RECIBIENDO;
    strlcpy(s_estado.msg, "recibiendo", sizeof s_estado.msg);
    portEXIT_CRITICAL(&s_mux);
    s_enBuf = 0;
    s_cab = Cabecera{};
    s_forzar = forzar;
    return true;
}

bool recibir(const uint8_t* d, size_t n) {
    if (estado().fase != Fase::RECIBIENDO) return false;
    if (s_enBuf < kCabecera) {
        const size_t k = n < kCabecera - s_enBuf ? n : kCabecera - s_enBuf;
        memcpy(s_buf + s_enBuf, d, k);
        s_enBuf += k;
        d += k;
        n -= k;
        if (s_enBuf == kCabecera && !procesarCabecera()) return false;
    }
    if (n == 0) return true;
    const uint32_t hechos = estado().hechos;
    if (hechos + n > s_cab.bytes) {
        abortar("el paquete trae mas datos que los anunciados");
        return false;
    }
    if (Update.write(const_cast<uint8_t*>(d), n) != n) {
        abortar(Update.errorString());
        return false;
    }
    mbedtls_sha256_update(&s_sha, d, n);
    portENTER_CRITICAL(&s_mux);
    s_estado.hechos = hechos + n;
    portEXIT_CRITICAL(&s_mux);
    return true;
}

bool terminar() {
    if (estado().fase != Fase::RECIBIENDO) return false;
    if (s_enBuf < kCabecera || estado().hechos != s_cab.bytes) {
        abortar("paquete incompleto");
        return false;
    }
    uint8_t hash[32];
    mbedtls_sha256_finish(&s_sha, hash);
    mbedtls_sha256_free(&s_sha);
    s_shaIniciado = false;
    if (!firmaValida(hash)) {
        Update.abort();
        fijar(Fase::ERROR, "FIRMA NO VALIDA: paquete descartado");
        return false;
    }
    if (!Update.end(true)) {
        fijar(Fase::ERROR, Update.errorString());
        return false;
    }
    char m[64];
    snprintf(m, sizeof m, "v%s instalada: reiniciando", s_cab.version);
    fijar(Fase::LISTO, m);
    s_reiniciarEn = millis() + 2000;
    return true;
}

void abortar(const char* motivo) {
    if (Update.isRunning()) Update.abort();
    if (s_shaIniciado) mbedtls_sha256_free(&s_sha);
    s_shaIniciado = false;
    s_enBuf = 0;
    fijar(Fase::ERROR, motivo);
}

bool desdeUrl(const char* url, bool forzar) {
    if (strncmp(url, "https://", 8) != 0) {
        fijar(Fase::ERROR, "la URL debe ser https://");
        return false;
    }
    if (!tls::horaValida()) {
        fijar(Fase::ERROR, "aun sin hora (NTP): no se puede validar el servidor");
        return false;
    }
    if (!empezar(forzar)) return false;
    strlcpy(s_url, url, sizeof s_url);
    if (xTaskCreatePinnedToCore(tareaUrl, "ota", 8192, nullptr, 1, nullptr, 0) != pdPASS) {
        abortar("sin memoria para la descarga");
        return false;
    }
    return true;
}

Estado estado() {
    portENTER_CRITICAL(&s_mux);
    const Estado e = s_estado;
    portEXIT_CRITICAL(&s_mux);
    return e;
}

}  // namespace ota
