// ============================================================================
//  voice.cpp - Pipeline de voz (heredado de la v1, ahora en una tarea)
// ============================================================================
#include "voice.h"
#include "config.h"
#include "settings.h"
#include "text_utils.h"
#include "wake.h"
#include "src/net/Tls.h"
#include <esp_task_wdt.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include "driver/i2s.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

namespace {

struct VoiceMsg { char text[200]; bool manual; };

QueueHandle_t colaTexto, colaResultado;
TaskHandle_t  tarea = nullptr;
volatile VoiceState estado = VS_OFF;
volatile bool enabled = false;
volatile bool flagListen = false, flagRecord = false, flagMicTest = false, flagRecal = false;

uint8_t *audioBuf = nullptr;
const size_t AUDIO_BUF_BYTES = (size_t)(SAMPLE_RATE * MAX_UTTERANCE_S) * 2;
volatile size_t ultimoAudioBytes = 0;
uint32_t protegidoHasta = 0;

// --- VAD adaptativo ---
uint32_t nivelRuido = 0, umbralVoz = VAD_MIN_THRESHOLD, umbralSilencio = VAD_MIN_THRESHOLD / 2;
volatile uint32_t nivelActual = 0;
uint32_t maxNivelVentana = 0, bloquesVentana = 0;   // diagnostico de la ventana de escucha

// Tras la palabra de activacion sabemos que el usuario va a hablar: el VAD de
// esa ventana es mas permisivo (umbral bajo, 2 bloques) y la grabacion no se
// descarta por "poca voz". Sin coste de falsos disparos: en modo offline el
// VAD nunca dispara por si solo.
bool ventanaPermisiva = false;
inline uint32_t umbralActivo() { return ventanaPermisiva ? max((uint32_t)120, nivelRuido * 3) : umbralVoz; }
inline int      bloquesActivos() { return ventanaPermisiva ? 2 : VAD_BLOQUES_VOZ; }
uint32_t energiaDisparo = 0;
size_t   muestrasVoz = 0;
int32_t  picoGrabacion = 0, picoCrudo = 0;
// Lo ultimo oido lo escribe la tarea de voz y lo lee la web (loopTask): copia
// fija bajo un cerrojo corto, no un String compartido (A8).
char        ultimoOido[160] = "";
portMUX_TYPE muxOido = portMUX_INITIALIZER_UNLOCKED;
uint32_t ultimoCiclo = 0;

// --- pre-buffer ---
const size_t PREROLL_SAMPLES = (size_t)SAMPLE_RATE * PREROLL_MS / 1000;
int16_t *preroll = nullptr;                   // en PSRAM (11 KB): la RAM interna escasea con ESP-SR
size_t  prerollPos = 0; bool prerollLleno = false;

void setEstado(VoiceState e) {
  estado = e;
#if RGB_LED_PIN >= 0
  uint8_t r = 0, g = 0, b = 0;
  switch (e) {
    case VS_OFF:       r = 20; g = 8;  b = 0;  break;   // ambar tenue: sin red/token
    case VS_IDLE:      r = 0;  g = 0;  b = 6;  break;
    case VS_RECORDING: r = 0;  g = 40; b = 0;  break;
    case VS_LISTENING: r = 0;  g = 40; b = 40; break;
    case VS_THINKING:  r = 45; g = 20; b = 0;  break;
    case VS_EXECUTING: r = 45; g = 20; b = 0;  break;
    case VS_OK:        r = 30; g = 0;  b = 45; break;
    case VS_ERROR:     r = 50; g = 0;  b = 0;  break;
  }
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  rgbLedWrite(RGB_LED_PIN, r, g, b);
#else
  neopixelWrite(RGB_LED_PIN, r, g, b);
#endif
#endif
}

bool i2sInit() {
  i2s_config_t c = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
    .sample_rate = SAMPLE_RATE,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT,
    .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,
    .communication_format = I2S_COMM_FORMAT_STAND_I2S,
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 8, .dma_buf_len = 256,
    .use_apll = false, .tx_desc_auto_clear = false, .fixed_mclk = 0
  };
  i2s_pin_config_t pins = { .bck_io_num = I2S_BCLK, .ws_io_num = I2S_WS,
                            .data_out_num = I2S_PIN_NO_CHANGE, .data_in_num = I2S_DIN };
  if (i2s_driver_install(I2S_PORT, &c, 0, NULL) != ESP_OK) return false;
  if (i2s_set_pin(I2S_PORT, &pins) != ESP_OK) return false;
  i2s_zero_dma_buffer(I2S_PORT);
  return true;
}

int readSamples16(int16_t *dst, int maxSamples) {
  static int32_t raw[256];
  static float dcIn = 0, dcOut = 0;
  int toRead = maxSamples < 256 ? maxSamples : 256;
  size_t bytesRead = 0;
  i2s_read(I2S_PORT, raw, toRead * sizeof(int32_t), &bytesRead, portMAX_DELAY);
  int n = bytesRead / sizeof(int32_t);
  picoCrudo = 0;
  for (int i = 0; i < n; i++) {
    float x = (float)(raw[i] >> 16);
    if (abs((int32_t)x) > picoCrudo) picoCrudo = abs((int32_t)x);
    float y = x - dcIn + 0.995f * dcOut;                  // quita el offset DC
    dcIn = x; dcOut = y;
    int32_t v = (int32_t)(y * MIC_GAIN);
    dst[i] = (int16_t)constrain(v, -32768, 32767);
  }
  return n;
}

uint32_t energia(const int16_t *b, int n) {
  if (n <= 0) return 0;
  uint32_t s = 0; for (int i = 0; i < n; i++) s += abs(b[i]);
  return s / n;
}

void prerollPush(const int16_t *src, int n) {
  for (int i = 0; i < n; i++) { preroll[prerollPos] = src[i]; if (++prerollPos >= PREROLL_SAMPLES) { prerollPos = 0; prerollLleno = true; } }
}
size_t prerollDump(int16_t *dst, size_t maxS) {
  size_t disp = prerollLleno ? PREROLL_SAMPLES : prerollPos; if (disp > maxS) disp = maxS;
  size_t ini = prerollLleno ? prerollPos : 0;
  for (size_t i = 0; i < disp; i++) dst[i] = preroll[(ini + (PREROLL_SAMPLES - disp) + i) % PREROLL_SAMPLES];
  prerollPos = 0; prerollLleno = false;
  return disp;
}

void actualizarUmbrales() {
  umbralVoz = max((uint32_t)VAD_MIN_THRESHOLD, nivelRuido * VAD_FACTOR);
  umbralSilencio = max((uint32_t)VAD_MIN_THRESHOLD / 2, nivelRuido * VAD_SILENCE_FACTOR);
}

void calibrarRuido(uint32_t ms) {
  int16_t chunk[256];
  uint32_t t0 = millis();
  while (millis() - t0 < 250) readSamples16(chunk, 256);
  uint64_t suma = 0; uint32_t bloques = 0; t0 = millis();
  while (millis() - t0 < ms) { int n = readSamples16(chunk, 256); if (n > 0) { suma += energia(chunk, n); bloques++; } }
  nivelRuido = bloques ? suma / bloques : 0;
  actualizarUmbrales();
  Serial.printf("[voz] ruido de fondo %u -> dispara sobre %u\n", nivelRuido, umbralVoz);
}

// Devuelve 1 = voz detectada (VAD), 2 = peticion manual (listen/record),
// 3 = palabra de activacion offline detectada, 0 = timeout.
// usarVad = false: solo escucha la wake word offline (modo reposo offline).
int waitForVoice(uint32_t timeoutMs, bool usarVad) {
  int16_t chunk[256];
  static int16_t bloqueWake[1024]; static int llenoWake = 0;   // acumula hasta chunkSamples()
  uint32_t t0 = millis(); int seguidos = 0;
  bool offline = Settings::modoVoz() == ModoVoz::OFFLINE && Wake::ready();
  maxNivelVentana = 0; bloquesVentana = 0;
  while (timeoutMs == 0 || millis() - t0 < timeoutMs) {
    esp_task_wdt_reset();
    if (!enabled) { vTaskDelay(pdMS_TO_TICKS(200)); continue; }
    if (flagListen || flagRecord) return 2;
    if (flagMicTest || flagRecal) return 0;
    int n = readSamples16(chunk, 256);
    if (n == 0) continue;
    prerollPush(chunk, n);
    uint32_t e = energia(chunk, n);
    nivelActual = e;
    if (e > maxNivelVentana) maxNivelVentana = e;
    bloquesVentana++;

    if (offline) {                                 // WakeNet escucha siempre en modo offline
      int want = Wake::chunkSamples();
      if (want > 1024) want = 1024;
      int copia = min(n, want - llenoWake);
      memcpy(bloqueWake + llenoWake, chunk, copia * sizeof(int16_t));
      llenoWake += copia;
      if (llenoWake >= want) { Wake::feed(bloqueWake, want); llenoWake = 0; }
      if (Wake::detected()) {
        llenoWake = 0;
        if (!usarVad) return 3;                    // reposo: activar
        t0 = millis();                             // ya esperando la orden: reinicia la ventana
        Serial.printf("[voz] \"%s\" otra vez: sigo escuchando\n", Wake::lastWord());
        continue;
      }
      if (!usarVad) {                              // reposo: el VAD no dispara nada
        if (e < umbralVoz) { nivelRuido = (nivelRuido * 15 + e) / 16; actualizarUmbrales(); }
        continue;
      }
    }

    if (protegidoHasta && (int32_t)(millis() - protegidoHasta) < 0) continue;   // v4: seguro al desbordar millis()
    if (e > umbralActivo()) { if (++seguidos >= bloquesActivos()) { energiaDisparo = e; return 1; } }
    else { seguidos = 0; nivelRuido = (nivelRuido * 15 + e) / 16; actualizarUmbrales(); }
  }
  return 0;
}

size_t recordUtterance(bool manual) {
  size_t maxS = AUDIO_BUF_BYTES / 2;
  int16_t *out = (int16_t *)audioBuf;
  size_t done = prerollDump(out, maxS);
  const size_t minS = manual ? maxS : (size_t)SAMPLE_RATE * MIN_UTTERANCE_MS / 1000;
  const size_t corte = (size_t)SAMPLE_RATE * SILENCE_STOP_MS / 1000;
  size_t silencio = 0; muestrasVoz = 0; picoGrabacion = 0;
  while (done < maxS) {
    esp_task_wdt_reset();
    int want = min((int)(maxS - done), 256);
    int n = readSamples16(out + done, want);
    if (n <= 0) break;
    uint32_t e = energia(out + done, n);
    silencio = e < umbralSilencio ? silencio + n : 0;
    if (e > umbralActivo()) muestrasVoz += n;
    for (int i = 0; i < n; i++) { int32_t a = abs(out[done + i]); if (a > picoGrabacion) picoGrabacion = a; }
    nivelActual = e;
    done += n;
    if (done > minS && silencio > corte) break;
  }
  ultimoAudioBytes = done * 2;
  return done * 2;
}

String extractLastText(const String &r) {
  int idx = r.lastIndexOf("\"text\""); if (idx < 0) return "";
  int colon = r.indexOf(':', idx); int q1 = r.indexOf('"', colon + 1); if (q1 < 0) return "";
  int q2 = r.indexOf('"', q1 + 1);
  while (q2 > 0 && r.charAt(q2 - 1) == '\\') q2 = r.indexOf('"', q2 + 1);
  return q2 < 0 ? "" : r.substring(q1 + 1, q2);
}

String transcribe(const uint8_t *pcm, size_t bytes) {
  char token[96];
  if (Settings::copiarToken(token, sizeof token) == 0) { Serial.println("[voz] falta token wit.ai"); return ""; }
  if (WiFi.status() != WL_CONNECTED) { Serial.println("[voz] sin conexion WiFi"); return ""; }
  if (!tls::horaValida()) { Serial.println("[voz] aun sin hora (NTP): no se puede validar el certificado"); return ""; }

  // Diagnostico: mbedTLS necesita ~50 KB de RAM INTERNA contigua para el
  // handshake; si no la hay, connect() falla con HTTP -1 sin mas explicacion.
  Serial.printf("[voz] heap libre %u, bloque interno mayor %u, pila libre tarea %u\n",
                ESP.getFreeHeap(),
                heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT),
                uxTaskGetStackHighWaterMark(NULL));
  WiFiClientSecure witClient;
  tls::configurar(witClient);   // v5: certificado de api.wit.ai comprobado (antes setInsecure)

  HTTPClient witHttp;
  witHttp.setTimeout(15000);
  // La subida tiene sus propios tiempos de espera (15 s + 15 s): mientras
  // dura, esta tarea sale del watchdog y vuelve a entrar al terminar.
  esp_task_wdt_delete(NULL);
  struct VuelveAlWdt { ~VuelveAlWdt() { esp_task_wdt_add(NULL); } } vuelve;

  if (!witHttp.begin(witClient, "api.wit.ai", 443, "/speech?v=20240401", true)) {
    Serial.println("[voz] no se pudo iniciar HTTPS con api.wit.ai");
    return "";
  }

  witHttp.addHeader("Authorization", String("Bearer ") + token);
  memset(token, 0, sizeof token);
  witHttp.addHeader("Content-Type", "audio/raw;encoding=signed-integer;bits=16;rate=16000;endian=little");

  uint32_t t0 = millis();
  String text = "";
  int code = witHttp.POST((uint8_t *)pcm, bytes);
  if (code == 200) {
    text = extractLastText(witHttp.getString());
  } else if (code < 0) {
    char err[100] = "";
    witClient.lastError(err, sizeof(err));
    Serial.printf("[voz] wit.ai error HTTP %d: %s | TLS: %s\n", code, witHttp.errorToString(code).c_str(), err);
  } else {
    String resp = witHttp.getString();
    Serial.printf("[voz] wit.ai HTTP %d: %s\n", code, resp.substring(0, 80).c_str());
  }
  witHttp.end();
  witClient.stop();

#if LOG_TEXTO_USUARIO
  Serial.printf("[voz] %.1f s de audio -> wit.ai en %lu ms: \"%s\"\n", bytes / 2.0f / SAMPLE_RATE, millis() - t0, text.c_str());
#else   // M3: en produccion no se escribe lo que dice el usuario
  Serial.printf("[voz] %.1f s de audio -> wit.ai en %lu ms: %u caracteres\n", bytes / 2.0f / SAMPLE_RATE, millis() - t0,
                text.length());
#endif
  return text;
}

// Graba + transcribe. Devuelve "" si se descarto por ruido.
String capturar(bool manual) {
  setEstado(VS_RECORDING);
  size_t bytes = recordUtterance(manual);
  size_t vozMs = muestrasVoz * 1000 / SAMPLE_RATE;
  if (vozMs < MIN_VOZ_MS && !manual) {
    Serial.printf("[voz] ruido descartado (%u ms de voz, disparo %u)\n", (unsigned)vozMs, energiaDisparo);
    return "";
  }
  setEstado(VS_THINKING);
  String t = transcribe(audioBuf, bytes);
  portENTER_CRITICAL(&muxOido);
  strlcpy(ultimoOido, t.c_str(), sizeof ultimoOido);
  portEXIT_CRITICAL(&muxOido);
  return t;
}

void entregar(const String &texto, bool manual) {
  VoiceMsg m; strlcpy(m.text, texto.c_str(), sizeof(m.text)); m.manual = manual;
  setEstado(VS_EXECUTING);
  xQueueReset(colaResultado);   // v4: descarta un resultado que llego tarde (de una orden anterior)
  xQueueSend(colaTexto, &m, 0);
  bool ok = false;
  // Con LLM, Jarvis interpreta antes de ejecutar: puede tardar unos segundos.
  if (xQueueReceive(colaResultado, &ok, pdMS_TO_TICKS(VOICE_RESULT_TIMEOUT_MS)) == pdTRUE) setEstado(ok ? VS_OK : VS_ERROR);
  vTaskDelay(pdMS_TO_TICKS(700));
}

void micTest(uint32_t ms) {
  Serial.println("\n=== TEST DE MICROFONO === (habla, aplaude o sopla)");
  int16_t chunk[256]; uint32_t t0 = millis(), tp = 0, ventana = 0, pico = 0; int32_t crudo = 0;
  while (millis() - t0 < ms) {
    esp_task_wdt_reset();
    int n = readSamples16(chunk, 256); if (n <= 0) continue;
    uint32_t e = energia(chunk, n); ventana = max(ventana, e); pico = max(pico, e); crudo = max(crudo, picoCrudo);
    nivelActual = e;
    if (millis() - tp > 200) {
      tp = millis(); int barras = min(40, (int)(ventana / 150));
      Serial.printf("%6u |", ventana); for (int i = 0; i < 40; i++) Serial.print(i < barras ? '#' : ' ');
      Serial.printf("| %s\n", ventana > umbralVoz ? "<-- dispara" : ""); ventana = 0;
    }
  }
  Serial.printf("--- pico crudo I2S %d | pico filtrado %u | umbral %u\n", (int)crudo, pico, umbralVoz);
  if (crudo == 0) Serial.println("NO LLEGA NADA del microfono: revisa SD->4, SCK->5, WS->6, VDD->3V3, GND, L/R->GND");
  else if (pico < umbralVoz) Serial.println("Llega, pero flojo: L/R a GND, acercate o sube MIC_GAIN");
  else Serial.println("MICROFONO OK");
}

void voiceTask(void *) {
  calibrarRuido(800);
  esp_task_wdt_add(NULL);          // v5 (A2): si esta tarea se cuelga, la placa se reinicia
  for (;;) {
    esp_task_wdt_reset();
    if (!enabled) { setEstado(VS_OFF); vTaskDelay(pdMS_TO_TICKS(300)); continue; }
    setEstado(VS_IDLE);
    if (flagMicTest) { flagMicTest = false; micTest(15000); continue; }
    if (flagRecal)   { flagRecal = false; calibrarRuido(800); continue; }

    const ModoVoz modo = Settings::modoVoz();
    bool modoOffline = modo == ModoVoz::OFFLINE && Wake::ready();
    // Modo offline SIN modelo WakeNet (particion "model" vacia): antes se
    // trataba cualquier frase como orden. Ahora solo se escucha con el boton.
    if (modo == ModoVoz::OFFLINE && !Wake::ready() && !flagListen && !flagRecord) {
      vTaskDelay(pdMS_TO_TICKS(100));
      continue;
    }
    int why = waitForVoice(0, !modoOffline);
    if (why == 0) continue;

    bool manual = flagRecord, sinWake = flagListen || flagRecord || why == 3;
    flagListen = flagRecord = false;
    uint32_t t0 = millis();

    if (why == 3) {                                // palabra de activacion detectada en la placa
      Serial.printf("[voz] \"%s\" detectada (offline)\n", Wake::lastWord());
      setEstado(VS_LISTENING);
      ventanaPermisiva = true;
      if (waitForVoice(LISTEN_TIMEOUT_MS, true) != 1) {
        Serial.printf("[voz] no dijiste la orden (nivel max %u, umbral %u en %u ms)\n",
                      maxNivelVentana, umbralActivo(), (unsigned)LISTEN_TIMEOUT_MS);
        ventanaPermisiva = false;
        setEstado(VS_ERROR); vTaskDelay(pdMS_TO_TICKS(400));
        continue;
      }
    }

    String texto = capturar(manual);
    ventanaPermisiva = false;
    if (manual) { protegidoHasta = millis() + 30000; }
    if (texto.length() == 0) {
      if (muestrasVoz * 1000 / SAMPLE_RATE >= MIN_VOZ_MS || manual) { setEstado(VS_ERROR); vTaskDelay(pdMS_TO_TICKS(500)); }
      continue;
    }

    String orden = texto;
    if (modo == ModoVoz::ONLINE && !sinWake) {
      String palabra;
      { Settings::Bloqueo b; palabra = cfg.wakeWord; }
      String norm = normalizar(texto), wake = normalizar(palabra);
      // busca la wake word (tolerando 1 letra) y se queda con lo que sigue
      int fin = -1, ini = 0;
      int tol = wake.length() <= 6 ? 1 : 2;
      while (ini < (int)norm.length()) {
        int f = norm.indexOf(' ', ini); if (f < 0) f = norm.length();
        String p = norm.substring(ini, f);
        if (p == wake || distancia(p, wake) <= tol) { fin = f; break; }
        ini = f + 1;
      }
      if (fin < 0) { Serial.printf("[voz] ignorado (sin \"%s\")\n", cfg.wakeWord.c_str()); continue; }
      orden = norm.substring(fin); orden.trim();
      if (orden.length() == 0) {
        setEstado(VS_LISTENING);
        Serial.println("[voz] te escucho...");
        ventanaPermisiva = true;
        if (waitForVoice(LISTEN_TIMEOUT_MS, true) != 1) { ventanaPermisiva = false; setEstado(VS_ERROR); vTaskDelay(pdMS_TO_TICKS(500)); continue; }
        orden = capturar(false);
        ventanaPermisiva = false;
        if (orden.length() == 0) { setEstado(VS_ERROR); vTaskDelay(pdMS_TO_TICKS(500)); continue; }
      }
    }
    ultimoCiclo = millis() - t0;
    entregar(orden, manual);
  }
}

} // namespace

namespace Voice {

bool begin() {
  preroll = (int16_t *)ps_malloc(PREROLL_SAMPLES * sizeof(int16_t));
  if (!preroll) preroll = (int16_t *)malloc(PREROLL_SAMPLES * sizeof(int16_t));
  audioBuf = (uint8_t *)ps_malloc(AUDIO_BUF_BYTES);
  if (!audioBuf) audioBuf = (uint8_t *)malloc(AUDIO_BUF_BYTES);
  if (!audioBuf || !preroll) { Serial.println("[voz] sin memoria para audio"); return false; }
  if (!i2sInit()) { Serial.println("[voz] error I2S"); return false; }
  if (Wake::begin("jarvis")) { Wake::setSensitivity(cfg.wakeSens); Serial.printf("[voz] wake word offline: \"%s\"\n", Wake::word()); }
  else Serial.println("[voz] sin modelo WakeNet: usa el modo online o revisa la particion \"model\"");
  colaTexto = xQueueCreate(4, sizeof(VoiceMsg));
  colaResultado = xQueueCreate(2, sizeof(bool));
  setEstado(VS_OFF);
  // 24 KB de pila: HTTPS (mbedTLS) necesita bastante.
  // Core 1: el core 0 lo ocupan el driver WiFi y lwIP; con la tarea alli la
  // subida TLS de 160 KB se atascaba (HTTP -1/-3, wit.ai "no body").
  xTaskCreatePinnedToCore(voiceTask, "voz", 24576, nullptr, 1, &tarea, 1);
  return true;
}

void setEnabled(bool en) { enabled = en; }
VoiceState state() { return estado; }
const char *stateName() {
  switch (estado) {
    case VS_IDLE: return "idle"; case VS_RECORDING: return "recording"; case VS_LISTENING: return "listening";
    case VS_THINKING: return "thinking"; case VS_EXECUTING: return "executing";
    case VS_OK: return "ok"; case VS_ERROR: return "error"; default: return "off";
  }
}
const char *offlineWakeWord() { return Wake::word(); }
void setWakeSensitivity(int nivel) { Wake::setSensitivity(nivel); }
bool offlineReady() { return Wake::ready(); }
void listenNow() { flagListen = true; }
void recordSample() { flagRecord = true; }
void requestMicTest() { flagMicTest = true; }
void recalibrate() { flagRecal = true; }

bool popText(String &texto, bool &manual) {
  VoiceMsg m;
  if (xQueueReceive(colaTexto, &m, 0) != pdTRUE) return false;
  texto = m.text; manual = m.manual;
  return true;
}
void setResult(bool ok) { xQueueSend(colaResultado, &ok, 0); }

uint32_t nivel() { return nivelActual; }
uint32_t umbral() { return umbralVoz; }
uint32_t ruido() { return nivelRuido; }
int32_t  pico() { return picoGrabacion; }
String   lastHeard() {
  char copia[sizeof ultimoOido];
  portENTER_CRITICAL(&muxOido);
  memcpy(copia, ultimoOido, sizeof copia);
  portEXIT_CRITICAL(&muxOido);
  return String(copia);
}
uint32_t lastCycleMs() { return ultimoCiclo; }
const uint8_t *audio(size_t &bytes) { bytes = ultimoAudioBytes; return audioBuf; }

} // namespace Voice
