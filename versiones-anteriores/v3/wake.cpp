// ============================================================================
//  wake.cpp - WakeNet (ESP-SR) alimentado con nuestro propio audio I2S
// ----------------------------------------------------------------------------
//  Dos tareas de esp-sr: feed() lo llamamos nosotros desde la tarea de voz con
//  cada bloque del microfono; fetch() bloquea, asi que corre en su tarea propia
//  y deja una bandera cuando WakeNet reconoce la palabra.
// ============================================================================
#include "wake.h"
#include "config.h"

#if ESP_ARDUINO_VERSION_MAJOR >= 3 && __has_include("esp_afe_sr_iface.h")
#define TIENE_ESP_SR 1
extern "C" {
#include "esp_afe_sr_iface.h"
#include "esp_afe_sr_models.h"
#include "esp_wn_iface.h"
#include "esp_wn_models.h"
#include "model_path.h"
#if __has_include("esp_afe_config.h")
#include "esp_afe_config.h"
#endif
}
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#else
#define TIENE_ESP_SR 0
#endif

namespace {

#if TIENE_ESP_SR
srmodel_list_t       *modelos  = nullptr;
const esp_afe_sr_iface_t *afe = nullptr;
esp_afe_sr_data_t    *afeData  = nullptr;
char                 *wnNombre = nullptr;
int                   chunk    = 512;
#endif
volatile bool listo = false, pausado = false, detectado = false;
volatile int  ultimoModelo = 1;
int    nivelSens = 2;
String palabra, palabra2;

#if TIENE_ESP_SR
void fetchTask(void *) {
  for (;;) {
    afe_fetch_result_t *res = afe->fetch(afeData);
    if (!res || res->ret_value == ESP_FAIL) { vTaskDelay(pdMS_TO_TICKS(10)); continue; }
    if (res->wakeup_state == WAKENET_DETECTED && !pausado) { ultimoModelo = res->wakenet_model_index; detectado = true; }
  }
}

// "wn9_alexa" -> "Alexa", "wn9_hiesp" -> "Hi ESP"
String legible(const char *modelo) {
  String m = modelo ? modelo : "";
  int u = m.indexOf('_'); if (u >= 0) m = m.substring(u + 1);
  if (m.startsWith("alexa"))   return "Alexa";
  if (m.startsWith("hiesp"))   return "Hi ESP";
  if (m.startsWith("hilexin")) return "Hi Lexin";
  if (m.startsWith("jarvis"))  return "Jarvis";
  if (m.startsWith("computer")) return "Computer";
  if (m.startsWith("sophia"))  return "Sophia";
  if (m.startsWith("mycroft")) return "Mycroft";
  if (m.startsWith("heywillow") || m.startsWith("hiwillow")) return "Hey Willow";
  if (m.startsWith("himfive")) return "Hi M Five";
  if (m.startsWith("hijason")) return "Hi Jason";
  m.setCharAt(0, toupper(m[0]));
  return m;
}
#endif

} // namespace

namespace Wake {

bool begin(const char *preferido) {
#if TIENE_ESP_SR
  modelos = esp_srmodel_init("model");
  if (!modelos || modelos->num <= 0) { Serial.println("[wake] no hay modelos en la particion \"model\""); return false; }
  for (int i = 0; i < modelos->num; i++) Serial.printf("[wake] modelo disponible: %s\n", modelos->model_name[i]);
  wnNombre = esp_srmodel_filter(modelos, ESP_WN_PREFIX, (char *)preferido);
  if (!wnNombre) wnNombre = esp_srmodel_filter(modelos, ESP_WN_PREFIX, NULL);   // el que haya
  if (!wnNombre) { Serial.println("[wake] ningun modelo WakeNet"); return false; }

#if __has_include("esp_afe_config.h")
  // esp-sr 2.x: "M" = 1 microfono, sin canal de referencia (no hay AEC)
  afe_config_t *cfg = afe_config_init("M", modelos, AFE_TYPE_SR, AFE_MODE_LOW_COST);
  cfg->wakenet_model_name = wnNombre;
  // Segundo hueco del AFE: otra palabra distinta del paquete si la hay; si no,
  // ninguna (dejar la misma dos veces duplica la inferencia sin beneficio).
  cfg->wakenet_model_name_2 = NULL;
  for (int i = 0; i < modelos->num; i++)
    if (strncmp(modelos->model_name[i], ESP_WN_PREFIX, strlen(ESP_WN_PREFIX)) == 0 && strcmp(modelos->model_name[i], wnNombre) != 0)
      { cfg->wakenet_model_name_2 = modelos->model_name[i]; break; }
  cfg->wakenet_init = true;
  cfg->aec_init = false;
  cfg->vad_init = false;
  // NS (WebRTC) cuesta ~24 KB de RAM interna, que mbedTLS necesita para el
  // TLS de wit.ai; WakeNet funciona bien sin el. AGC si se queda (es barato).
  cfg->ns_init = false;
  cfg->agc_init = true;
  cfg->pcm_config.sample_rate = SAMPLE_RATE;
  afe = esp_afe_handle_from_config(cfg);
  afeData = afe->create_from_config(cfg);
  afe_config_free(cfg);
#else
  // esp-sr 1.x
  afe_config_t cfg = AFE_CONFIG_DEFAULT();
  cfg.wakenet_model_name = wnNombre;
  cfg.wakenet_init = true;
  cfg.aec_init = false;
  cfg.vad_init = false;
  cfg.pcm_config.total_ch_num = 1;
  cfg.pcm_config.mic_num = 1;
  cfg.pcm_config.ref_num = 0;
  cfg.pcm_config.sample_rate = SAMPLE_RATE;
  afe = (esp_afe_sr_iface_t *)&ESP_AFE_SR_HANDLE;
  afeData = afe->create_from_config(&cfg);
#endif
  if (!afeData) { Serial.println("[wake] no se pudo crear el AFE (¿memoria?)"); return false; }
  chunk = afe->get_feed_chunksize(afeData);
  palabra = legible(wnNombre);
  // Si el AFE cargo una segunda palabra del paquete, la anotamos para el log.
  for (int i = 0; i < modelos->num; i++)
    if (strncmp(modelos->model_name[i], ESP_WN_PREFIX, strlen(ESP_WN_PREFIX)) == 0 && strcmp(modelos->model_name[i], wnNombre) != 0)
      { palabra2 = legible(modelos->model_name[i]); break; }
  setSensitivity(nivelSens);
  xTaskCreatePinnedToCore(fetchTask, "wake", 8192, nullptr, 5, nullptr, 0);
  listo = true;
  Serial.printf("[wake] WakeNet listo: %s (%s), bloque %d muestras\n", palabra.c_str(), wnNombre, chunk);
  return true;
#else
  (void)preferido;
  return false;
#endif
}

void setSensitivity(int nivel) {
  nivelSens = constrain(nivel, 0, 2);
#if TIENE_ESP_SR
  if (!afeData) return;
  if (nivelSens == 1) { afe->reset_wakenet_threshold(afeData, 1); afe->reset_wakenet_threshold(afeData, 2); return; }
  float th = nivelSens == 0 ? 0.80f : 0.55f;
  afe->set_wakenet_threshold(afeData, 1, th);
  afe->set_wakenet_threshold(afeData, 2, th);
  Serial.printf("[wake] sensibilidad %s (umbral %.2f)\n", nivelSens == 0 ? "baja" : "alta", th);
#endif
}
int sensitivity() { return nivelSens; }
const char *lastWord() { return (ultimoModelo == 2 && palabra2.length()) ? palabra2.c_str() : palabra.c_str(); }

bool ready() { return listo; }
const char *word() { return listo ? palabra.c_str() : ""; }
int chunkSamples() {
#if TIENE_ESP_SR
  return chunk;
#else
  return 512;
#endif
}

void feed(const int16_t *pcm, int n) {
#if TIENE_ESP_SR
  if (!listo || pausado) return;
  afe->feed(afeData, pcm);
#else
  (void)pcm; (void)n;
#endif
}

bool detected() {
  if (!detectado) return false;
  detectado = false;
  return true;
}

void pause()  { pausado = true;  detectado = false; }
void resume() { pausado = false; detectado = false; }

} // namespace Wake
