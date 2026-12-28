/*
 * ============================================================================
 *  Asistente de Voz ESP32-S3  ->  wit.ai (STT gratis)  ->  Adafruit IO (MQTT)
 *  + Portal de configuracion WiFi propio (no hay que editar el codigo)
 * ----------------------------------------------------------------------------
 *  Primer arranque (o sin red guardada, o con el boton BOOT presionado):
 *    - La placa crea su propio WiFi (AP) "Asistente-Voz".
 *    - Conectate a esa red y abre http://192.168.4.1 (suele salir solo).
 *    - Escanea redes, elige la tuya, y configura wit.ai + Adafruit IO + wake word.
 *    - Guarda: se reinicia y se conecta a tu red.
 *
 *  En marcha:
 *    1) Reposo: escucha el microfono (deteccion de energia). Sin internet.
 *    2) Al oir voz graba ~1.2 s y lo transcribe en wit.ai; si aparece la
 *       WAKE WORD -> "modo escucha".
 *    3) Graba 3 s, los pasa de voz a texto (wit.ai).
 *    4) Muestra el texto y controla un bombillo (brillo 0-100 %) por MQTT.
 *
 *  Hardware: ESP32-S3 + microfono I2S INMP441.  Ver README.md.
 * ============================================================================
 */

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include "driver/i2s.h"
#include "Adafruit_MQTT.h"
#include "Adafruit_MQTT_Client.h"
#include "portal_html.h"

// ============================================================================
//  1. CONSTANTES DE HARDWARE / AUDIO  (fijas; lo demas se configura en el portal)
// ============================================================================

// Pines del microfono INMP441 (I2S)
#define I2S_BCLK  5   // SCK
#define I2S_WS    6   // WS / LRCL
#define I2S_DIN   4   // SD (datos del mic)
#define I2S_PORT  I2S_NUM_0

// LED RGB integrado (WS2812). En la mayoria de ESP32-S3 DevKit es el GPIO 48;
// en algunas placas es el 38. Pon -1 si tu placa no lo tiene.
#define RGB_LED_PIN     48

// Boton para forzar el portal de configuracion (GPIO0 = BOOT en la mayoria de placas)
#define BOOT_BTN_PIN  0

// Audio / deteccion
#define SAMPLE_RATE       16000
#define MIC_GAIN          4
// Deteccion de voz: los umbrales NO son fijos, se calculan a partir del ruido
// de fondo medido al arrancar (un umbral fijo se dispara solo en un cuarto
// ruidoso y no oye nada en uno silencioso).
#define VAD_MIN_THRESHOLD 400     // suelo absoluto, por si el ruido es casi cero
#define VAD_FACTOR        5       // veces el ruido de fondo para empezar a grabar
#define VAD_SILENCE_FACTOR 2      // veces el ruido de fondo = sigue habiendo silencio
#define VAD_BLOQUES_VOZ   3       // bloques seguidos (16 ms c/u) para dar por buena la voz
#define PREROLL_MS        350     // audio guardado ANTES del disparo (no corta la 1a silaba)
#define MAX_UTTERANCE_S   5.0f    // tope de grabacion
#define MIN_UTTERANCE_MS  700     // no cortar la grabacion antes de esto
#define SILENCE_STOP_MS   700     // silencio seguido que cierra la grabacion
#define LISTEN_TIMEOUT_MS 6000    // espera del comando tras oir la wake word

// Estados del asistente. Va aqui arriba porque Arduino genera los prototipos de
// las funciones antes de esta seccion y necesita conocer ya el tipo.
enum Estado { EST_REPOSO, EST_GRABANDO, EST_ESCUCHA, EST_PENSANDO, EST_OK, EST_ERROR };

// Servidor STT y MQTT
const char *WIT_URL       = "https://api.wit.ai/speech?v=20240401";
#define AIO_SERVER        "io.adafruit.com"
#define AIO_SERVERPORT    1883
#define AP_SSID           "Asistente-Voz"   // nombre del WiFi que crea la placa

// Nombre de red (mDNS/Bonjour): en tu red sera http://vozagente.local
#define HOSTNAME          "vozagente"

// Tiempos de conexion
#define CONNECT_TIMEOUT_MS   15000   // por intento
#define CONNECT_ATTEMPTS     3       // intentos antes de rendirse
#define RESTART_DELAY_MS     8000    // espera antes de reiniciar tras exito en el portal

// ============================================================================
//  2. CONFIGURACION PERSISTENTE (NVS)
// ============================================================================

struct Config {
  String ssid, pass, witToken, aioUser, aioKey, wakeWord;
  bool   requireWake;
};
Config cfg;
Preferences prefs;

// Motivo del ultimo fallo de conexion (se guarda para poder mostrarlo en el portal).
String lastFail;

void loadConfig() {
  prefs.begin("asistente", true);
  cfg.ssid        = prefs.getString("ssid", "");
  cfg.pass        = prefs.getString("pass", "");
  cfg.witToken    = prefs.getString("wit", "");
  cfg.aioUser     = prefs.getString("aiouser", "");
  cfg.aioKey      = prefs.getString("aiokey", "");
  cfg.wakeWord    = prefs.getString("wake", "computadora");
  cfg.requireWake = prefs.getBool("reqwake", true);
  lastFail        = prefs.getString("lastfail", "");
  prefs.end();
}

void saveLastFail(const String &msg) {
  lastFail = msg;
  prefs.begin("asistente", false);
  prefs.putString("lastfail", msg);
  prefs.end();
}

void saveConfig() {
  prefs.begin("asistente", false);
  prefs.putString("ssid", cfg.ssid);
  prefs.putString("pass", cfg.pass);
  prefs.putString("wit", cfg.witToken);
  prefs.putString("aiouser", cfg.aioUser);
  prefs.putString("aiokey", cfg.aioKey);
  prefs.putString("wake", cfg.wakeWord);
  prefs.putBool("reqwake", cfg.requireWake);
  prefs.end();
}

// ============================================================================
//  3. OBJETOS GLOBALES
// ============================================================================

enum Mode { MODE_PORTAL, MODE_RUN };
Mode mode = MODE_PORTAL;

// Estado de la prueba de conexion que lanza el portal al pulsar "Guardar".
enum TestState { TEST_IDLE, TEST_PENDING, TEST_OK, TEST_FAIL };
TestState testState   = TEST_IDLE;
String    testMessage;
String    testIp;
uint32_t  restartAt   = 0;            // 0 = no reiniciar

WebServer server(80);
DNSServer dns;

WiFiClient mqttClient;
Adafruit_MQTT_Client  *mqtt       = nullptr;
Adafruit_MQTT_Publish *feedBrillo = nullptr;
Adafruit_MQTT_Publish *feedLuz    = nullptr;
String topicBrillo, topicLuz;

uint8_t *audioBuf = nullptr;
const size_t AUDIO_BUF_BYTES = (size_t)(SAMPLE_RATE * MAX_UTTERANCE_S) * 2;

// ============================================================================
//  4. ESTADO VISIBLE (LED RGB + serie + web)
// ============================================================================

Estado   estado = EST_REPOSO;
String   ultimoTexto;                 // ultima transcripcion recibida
String   ultimaAccion;                // ultimo comando ejecutado
uint32_t ultimoMs = 0;                // cuanto tardo el ultimo ciclo

const char *estadoNombre(Estado e) {
  switch (e) {
    case EST_GRABANDO: return "grabando";
    case EST_ESCUCHA:  return "escuchando";
    case EST_PENSANDO: return "pensando";
    case EST_OK:       return "listo";
    case EST_ERROR:    return "error";
    default:           return "reposo";
  }
}

// Colores del LED: azul=reposo, verde=grabando, cyan=te escucho,
// naranja=procesando, morado=comando ejecutado, rojo=error.
void setEstado(Estado e) {
  estado = e;
#if RGB_LED_PIN >= 0
  uint8_t r = 0, g = 0, b = 0;
  switch (e) {
    case EST_REPOSO:   r = 0;  g = 0;  b = 6;  break;
    case EST_GRABANDO: r = 0;  g = 40; b = 0;  break;
    case EST_ESCUCHA:  r = 0;  g = 40; b = 40; break;
    case EST_PENSANDO: r = 45; g = 20; b = 0;  break;
    case EST_OK:       r = 30; g = 0;  b = 45; break;
    case EST_ERROR:    r = 50; g = 0;  b = 0;  break;
  }
  neopixelWrite(RGB_LED_PIN, r, g, b);
#endif
}

String jsonEscape(const String &s) {
  String o;
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') { o += '\\'; o += c; }
    else if (c == '\n') o += ' ';
    else o += c;
  }
  return o;
}

// ============================================================================
//  5. AUDIO (I2S + INMP441)
// ============================================================================

bool i2sInit() {
  i2s_config_t c = {
    .mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_RX),
    .sample_rate = SAMPLE_RATE,
    .bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT, // INMP441: 24 bits en marco de 32
    .channel_format = I2S_CHANNEL_FMT_ONLY_LEFT,  // L/R a GND = canal izquierdo
    .communication_format = I2S_COMM_FORMAT_STAND_I2S,
    .intr_alloc_flags = ESP_INTR_FLAG_LEVEL1,
    .dma_buf_count = 8,
    .dma_buf_len = 256,
    .use_apll = false,
    .tx_desc_auto_clear = false,
    .fixed_mclk = 0
  };
  i2s_pin_config_t pins = {
    .bck_io_num = I2S_BCLK,
    .ws_io_num = I2S_WS,
    .data_out_num = I2S_PIN_NO_CHANGE,
    .data_in_num = I2S_DIN
  };
  if (i2s_driver_install(I2S_PORT, &c, 0, NULL) != ESP_OK) {
    Serial.println("ERROR: i2s_driver_install fallo.");
    return false;
  }
  if (i2s_set_pin(I2S_PORT, &pins) != ESP_OK) {
    Serial.println("ERROR: i2s_set_pin fallo.");
    return false;
  }
  i2s_zero_dma_buffer(I2S_PORT);
  return true;
}

// Lee hasta maxSamples del I2S, convierte 32->16 bits, quita la componente
// continua, aplica ganancia y recorta.
// El INMP441 tiene un offset DC apreciable: sin filtrarlo, la ganancia lo
// amplifica y el detector de voz lo confunde con ruido constante (se disparaba solo).
int32_t picoCrudo = 0;    // pico de la ultima lectura ANTES de filtrar (diagnostico)

int readSamples16(int16_t *dst, int maxSamples) {
  static int32_t raw[256];
  static float dcEntrada = 0, dcSalida = 0;
  int toRead = (maxSamples < 256) ? maxSamples : 256;
  size_t bytesRead = 0;
  i2s_read(I2S_PORT, raw, toRead * sizeof(int32_t), &bytesRead, portMAX_DELAY);
  int n = bytesRead / sizeof(int32_t);
  picoCrudo = 0;
  for (int i = 0; i < n; i++) {
    float x = (float)(raw[i] >> 16);        // 24 bits alineados a la izquierda -> 16 bits
    if (abs((int32_t)x) > picoCrudo) picoCrudo = abs((int32_t)x);
    float y = x - dcEntrada + 0.995f * dcSalida;   // paso alto de un polo (quita el DC)
    dcEntrada = x;
    dcSalida  = y;
    int32_t v = (int32_t)(y * MIC_GAIN);
    if (v > 32767)  v = 32767;
    if (v < -32768) v = -32768;
    dst[i] = (int16_t)v;
  }
  return n;
}

// Energia media de un bloque (0 = silencio absoluto).
uint32_t energia(const int16_t *b, int n) {
  if (n <= 0) return 0;
  uint32_t sum = 0;
  for (int i = 0; i < n; i++) sum += abs(b[i]);
  return sum / n;
}

// --- Pre-buffer circular -----------------------------------------------------
// Guarda los ultimos PREROLL_MS de audio mientras esperamos voz. Sin esto la
// grabacion empieza DESPUES del disparo y se pierde la primera silaba
// (por eso una wake word corta como "casita" se oia como "sita").
const size_t PREROLL_SAMPLES = (size_t)SAMPLE_RATE * PREROLL_MS / 1000;
int16_t  preroll[PREROLL_SAMPLES];
size_t   prerollPos  = 0;
bool     prerollLleno = false;

void prerollPush(const int16_t *src, int n) {
  for (int i = 0; i < n; i++) {
    preroll[prerollPos] = src[i];
    if (++prerollPos >= PREROLL_SAMPLES) { prerollPos = 0; prerollLleno = true; }
  }
}

// Vuelca el pre-buffer al principio del destino. Devuelve muestras copiadas.
size_t prerollDump(int16_t *dst, size_t maxSamples) {
  size_t disponibles = prerollLleno ? PREROLL_SAMPLES : prerollPos;
  if (disponibles > maxSamples) disponibles = maxSamples;
  size_t inicio = prerollLleno ? prerollPos : 0;
  for (size_t i = 0; i < disponibles; i++)
    dst[i] = preroll[(inicio + (PREROLL_SAMPLES - disponibles) + i) % PREROLL_SAMPLES];
  return disponibles;
}

void prerollReset() { prerollPos = 0; prerollLleno = false; }

// --- Umbrales adaptativos ----------------------------------------------------
uint32_t nivelRuido    = 0;      // energia media del ambiente en reposo
uint32_t umbralVoz     = VAD_MIN_THRESHOLD;
uint32_t umbralSilencio = VAD_MIN_THRESHOLD / 2;
uint32_t energiaDisparo = 0;     // energia que disparo la ultima grabacion
size_t   muestrasVoz    = 0;     // muestras con energia de voz en la ultima grabacion
uint32_t nivelActual    = 0;     // nivel de sonido ahora mismo (vumetro web)
int32_t  picoGrabacion  = 0;     // pico de la ultima grabacion (0-32767), para ajustar MIC_GAIN
size_t   ultimoAudioBytes = 0;   // tamano de la ultima grabacion (para oirla)
bool     grabarAhora    = false; // peticion de grabacion manual desde la web
bool     capturaManual  = false; // la grabacion en curso la pediste tu, no el VAD
uint32_t protegidoHasta = 0;     // hasta cuando no se sobrescribe la grabacion manual

void actualizarUmbrales() {
  umbralVoz = nivelRuido * VAD_FACTOR;
  if (umbralVoz < VAD_MIN_THRESHOLD) umbralVoz = VAD_MIN_THRESHOLD;
  umbralSilencio = nivelRuido * VAD_SILENCE_FACTOR;
  if (umbralSilencio < VAD_MIN_THRESHOLD / 2) umbralSilencio = VAD_MIN_THRESHOLD / 2;
}

// Mide el ruido de fondo del sitio donde este la placa. Los primeros bloques
// del I2S son basura, asi que se descartan.
void calibrarRuido(uint32_t ms) {
  int16_t chunk[256];
  uint32_t start = millis();
  while (millis() - start < 250) readSamples16(chunk, 256);   // descarta transitorio

  uint64_t suma = 0;
  uint32_t bloques = 0;
  start = millis();
  while (millis() - start < ms) {
    int n = readSamples16(chunk, 256);
    if (n <= 0) continue;
    suma += energia(chunk, n);
    bloques++;
  }
  nivelRuido = bloques ? (uint32_t)(suma / bloques) : 0;
  actualizarUmbrales();
  Serial.printf("Ruido de fondo: %u  ->  dispara por encima de %u\n", nivelRuido, umbralVoz);
}

// Espera hasta detectar voz o hasta agotar timeoutMs (0 = infinito).
// Mientras espera va llenando el pre-buffer.
// Exige VAD_BLOQUES_VOZ bloques seguidos por encima del umbral, para que un
// golpe o un clic aislado no gaste una peticion a wit.ai. Durante el silencio
// reajusta el nivel de ruido, por si cambia el ambiente.
bool waitForVoice(uint32_t timeoutMs) {
  int16_t chunk[256];
  uint32_t start = millis();
  int seguidos = 0;
  while (timeoutMs == 0 || (millis() - start) < timeoutMs) {
    server.handleClient();                   // mantiene viva la web mientras escucha

    if (grabarAhora) { grabarAhora = false; capturaManual = true; return true; }

    if (Serial.available()) {                // atajos por el monitor serie
      char c = Serial.read();
      if (c == 'm' || c == 'M') testMicrofono(15000);
      else if (c == 'c' || c == 'C') calibrarRuido(800);
    }

    int n = readSamples16(chunk, 256);
    if (n == 0) continue;
    prerollPush(chunk, n);
    uint32_t e = energia(chunk, n);
    nivelActual = e;                         // vumetro de la web

    // Tras una grabacion manual dejamos unos segundos sin disparar, para que
    // un ruido cualquiera no te sobrescriba el audio antes de escucharlo.
    if (protegidoHasta && millis() < protegidoHasta) continue;

    if (e > umbralVoz) {
      if (++seguidos >= VAD_BLOQUES_VOZ) { energiaDisparo = e; return true; }
    } else {
      seguidos = 0;
      nivelRuido = (nivelRuido * 15 + e) / 16;   // media movil lenta
      actualizarUmbrales();
    }
  }
  return false;
}

// Graba una frase completa: arranca con el pre-buffer y corta sola cuando
// detecta SILENCE_STOP_MS de silencio (o al llegar a maxSeconds).
// Devuelve los bytes grabados. Asi una orden corta no gasta los 5 s enteros.
size_t recordUtterance(float maxSeconds) {
  size_t maxSamples = (size_t)(SAMPLE_RATE * maxSeconds);
  if (maxSamples * 2 > AUDIO_BUF_BYTES) maxSamples = AUDIO_BUF_BYTES / 2;
  int16_t *out = (int16_t *)audioBuf;

  size_t done = prerollDump(out, maxSamples);
  prerollReset();

  // En una grabacion manual no cortamos por silencio: grabamos el tramo entero
  // para darte tiempo a hablar despues de pulsar el boton.
  const size_t minSamples = capturaManual
                              ? maxSamples
                              : (size_t)SAMPLE_RATE * MIN_UTTERANCE_MS / 1000;
  const size_t silencioCorte  = (size_t)SAMPLE_RATE * SILENCE_STOP_MS  / 1000;
  size_t silencioSeguido = 0;
  muestrasVoz = 0;
  picoGrabacion = 0;

  while (done < maxSamples) {
    int want = (int)(maxSamples - done);
    if (want > 256) want = 256;
    int n = readSamples16(out + done, want);
    if (n <= 0) break;
    uint32_t e = energia(out + done, n);
    if (e < umbralSilencio) silencioSeguido += n;
    else                    silencioSeguido = 0;
    if (e > umbralVoz)      muestrasVoz += n;
    for (int i = 0; i < n; i++) {
      int32_t a = abs(out[done + i]);
      if (a > picoGrabacion) picoGrabacion = a;
    }
    done += n;
    if (done > minSamples && silencioSeguido > silencioCorte) break;
  }
  ultimoAudioBytes = done * 2;      // queda disponible en /audio.wav para escucharla
  return done * 2;
}

// ============================================================================
//  5b. PRUEBA DEL MICROFONO
// ============================================================================

// Vumetro por el monitor serie. Distingue "no llega nada" (cableado) de
// "llega pero muy bajo" (ganancia o distancia).
void testMicrofono(uint32_t ms) {
  Serial.println("\n=== TEST DE MICROFONO ===");
  Serial.println("Habla, aplaude o sopla. La barra debe moverse.\n");
  int16_t chunk[256];
  uint32_t start = millis(), ultimoPrint = 0;
  uint32_t picoVentana = 0, picoGlobal = 0;
  int32_t  crudoMax = 0;

  while (millis() - start < ms) {
    int n = readSamples16(chunk, 256);
    if (n <= 0) continue;
    uint32_t e = energia(chunk, n);
    if (e > picoVentana) picoVentana = e;
    if (e > picoGlobal)  picoGlobal  = e;
    if (picoCrudo > crudoMax) crudoMax = picoCrudo;

    if (millis() - ultimoPrint > 200) {
      ultimoPrint = millis();
      int barras = picoVentana / 150;
      if (barras > 40) barras = 40;
      Serial.printf("%6u |", picoVentana);
      for (int i = 0; i < 40; i++) Serial.print(i < barras ? '#' : ' ');
      Serial.printf("| %s\n", picoVentana > umbralVoz ? "<-- dispara" : "");
      picoVentana = 0;
    }
  }

  Serial.println("\n--- RESULTADO ---");
  Serial.printf("Pico crudo del I2S: %d   |   Pico filtrado: %u   |   Umbral: %u\n",
                (int)crudoMax, picoGlobal, umbralVoz);
  if (crudoMax == 0) {
    Serial.println("NO LLEGA NADA del microfono. Revisa el cableado:");
    Serial.println("  SD->GPIO4   SCK->GPIO5   WS->GPIO6   VDD->3V3   GND->GND");
  } else if (picoGlobal < umbralVoz) {
    Serial.println("Llegan datos, pero muy flojos. Comprueba:");
    Serial.println("  - L/R del INMP441 debe ir a GND (si no, graba silencio).");
    Serial.println("  - Acercate al microfono o sube MIC_GAIN en el .ino.");
  } else {
    Serial.println("MICROFONO OK: el nivel supera el umbral de disparo.");
  }
  Serial.println("Para oir lo ultimo grabado: http://vozagente.local/audio.wav\n");
}

// ============================================================================
//  6. STT (wit.ai)  -  voz a texto, gratis
// ============================================================================

String extractLastText(const String &r) {
  int idx = r.lastIndexOf("\"text\"");
  if (idx < 0) return "";
  int colon = r.indexOf(':', idx);
  int q1 = r.indexOf('"', colon + 1);
  if (q1 < 0) return "";
  int q2 = r.indexOf('"', q1 + 1);
  while (q2 > 0 && r.charAt(q2 - 1) == '\\') q2 = r.indexOf('"', q2 + 1);
  if (q2 < 0) return "";
  return r.substring(q1 + 1, q2);
}

// Cliente TLS y HTTP persistentes: montar el handshake TLS en cada peticion
// costaba ~1,5 s. Reutilizando la conexion la 2a y siguientes son mucho mas rapidas.
WiFiClientSecure witClient;
HTTPClient       witHttp;
bool             witListo = false;

String transcribe(uint8_t *pcm, size_t bytes) {
  if (cfg.witToken.length() == 0) { Serial.println("(falta token wit.ai)"); return ""; }
  if (!witListo) {
    witClient.setInsecure();
    witClient.setTimeout(12);
    witListo = true;
  }
  uint32_t t0 = millis();
  witHttp.setReuse(true);                       // mantiene viva la conexion TLS
  if (!witHttp.begin(witClient, WIT_URL)) return "";
  witHttp.addHeader("Authorization", "Bearer " + cfg.witToken);
  witHttp.addHeader("Content-Type",
                    "audio/raw;encoding=signed-integer;bits=16;rate=16000;endian=little");
  String text = "";
  int code = witHttp.POST(pcm, bytes);
  if (code == 200) text = extractLastText(witHttp.getString());
  else Serial.printf("   wit.ai HTTP %d: %s\n", code, witHttp.getString().c_str());
  witHttp.end();
  Serial.printf("   (%.1f s de audio -> wit.ai en %lu ms)\n",
                bytes / 2.0f / SAMPLE_RATE, millis() - t0);
  return text;
}

// ============================================================================
//  6b. COMPARACION TOLERANTE DE LA WAKE WORD
// ============================================================================

// Pasa a minusculas, quita acentos/enes y convierte la puntuacion en espacios,
// para que "¡Casita!" y "casita" sean lo mismo.
String normalizar(const String &s) {
  String o;
  o.reserve(s.length());
  bool espacioPrevio = true;
  for (size_t i = 0; i < s.length(); i++) {
    unsigned char c = (unsigned char)s[i];
    char sal = 0;
    if (c == 0xC3 && i + 1 < s.length()) {          // UTF-8: acentos y ñ
      unsigned char d = (unsigned char)s[++i];
      switch (d) {
        case 0xA1: case 0x81: sal = 'a'; break;
        case 0xA9: case 0x89: sal = 'e'; break;
        case 0xAD: case 0x8D: sal = 'i'; break;
        case 0xB3: case 0x93: sal = 'o'; break;
        case 0xBA: case 0x9A: case 0xBC: case 0x9C: sal = 'u'; break;
        case 0xB1: case 0x91: sal = 'n'; break;
        default: sal = 0; break;
      }
    } else if (c >= 'A' && c <= 'Z') sal = (char)(c + 32);
    else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) sal = (char)c;

    if (sal) { o += sal; espacioPrevio = false; }
    else if (!espacioPrevio) { o += ' '; espacioPrevio = true; }
  }
  o.trim();
  return o;
}

// Distancia de edicion (cuantas letras hay que cambiar para pasar de a a b).
int distancia(const String &a, const String &b) {
  int la = a.length(), lb = b.length();
  if (abs(la - lb) > 3 || lb > 30 || la > 30) return 99;
  uint8_t prev[32], cur[32];
  for (int j = 0; j <= lb; j++) prev[j] = j;
  for (int i = 1; i <= la; i++) {
    cur[0] = i;
    for (int j = 1; j <= lb; j++) {
      uint8_t coste = (a[i - 1] == b[j - 1]) ? 0 : 1;
      uint8_t m = prev[j] + 1;
      if (cur[j - 1] + 1 < m)      m = cur[j - 1] + 1;
      if (prev[j - 1] + coste < m) m = prev[j - 1] + coste;
      cur[j] = m;
    }
    memcpy(prev, cur, lb + 1);
  }
  return prev[lb];
}

// Busca la wake word en el texto ya normalizado, admitiendo que wit.ai se
// equivoque en una letra ("cosita", "gacita", "casitas" valen por "casita").
// Devuelve la posicion justo DESPUES de la wake word, o -1 si no aparece.
int buscarWake(const String &texto, const String &wake) {
  if (wake.length() == 0) return 0;
  if (wake.indexOf(' ') >= 0) {                 // wake word de varias palabras
    int i = texto.indexOf(wake);
    return (i < 0) ? -1 : i + wake.length();
  }
  int tolerancia = (wake.length() <= 6) ? 1 : 2;
  int ini = 0;
  while (ini < (int)texto.length()) {
    int fin = texto.indexOf(' ', ini);
    if (fin < 0) fin = texto.length();
    String palabra = texto.substring(ini, fin);
    if (palabra == wake || distancia(palabra, wake) <= tolerancia) return fin;
    ini = fin + 1;
  }
  return -1;
}

// ============================================================================
//  7. INTERPRETACION DEL COMANDO (espanol -> brillo 0-100)
// ============================================================================

int spanishNumber(const String &t) {
  struct { const char *w; int v; } tens[] = {
    {"cien", 100}, {"noventa", 90}, {"ochenta", 80}, {"setenta", 70},
    {"sesenta", 60}, {"cincuenta", 50}, {"cuarenta", 40}, {"treinta", 30},
    {"veinte", 20}, {"diez", 10}, {"cero", 0}
  };
  struct { const char *w; int v; } units[] = {
    {"nueve", 9}, {"ocho", 8}, {"siete", 7}, {"seis", 6}, {"cinco", 5},
    {"cuatro", 4}, {"tres", 3}, {"dos", 2}, {"uno", 1}, {"una", 1}
  };
  for (auto &d : tens) {
    if (t.indexOf(d.w) >= 0) {
      int val = d.v;
      if (val < 100)
        for (auto &u : units)
          if (t.indexOf(u.w) >= 0) { val += u.v; break; }
      return val;
    }
  }
  for (auto &u : units) if (t.indexOf(u.w) >= 0) return u.v;
  return -1;
}

int extractNumber(const String &t) {
  for (int i = 0; i < (int)t.length(); i++) {
    if (isDigit(t[i])) {
      String num = "";
      int j = i;
      while (j < (int)t.length() && isDigit(t[j])) num += t[j++];
      return num.toInt();
    }
  }
  return spanishNumber(t);
}

void publishBrillo(int b) {
  if (b < 0) b = 0;
  if (b > 100) b = 100;
  Serial.printf("   >> brillo = %d%%\n", b);
  ultimaAccion = "brillo " + String(b) + "%";
  if (feedBrillo) feedBrillo->publish((int32_t)b);
}

void publishLuz(const char *luz) {
  Serial.printf("   >> luz = %s\n", luz);
  if (feedLuz) feedLuz->publish(luz);
}

// Devuelve true si entendio un comando. Normaliza para que "máximo" (como lo
// escribe wit.ai, con tilde) coincida con "maximo".
bool handleCommand(const String &raw) {
  String t = normalizar(raw);

  if (t.indexOf("apaga") >= 0 || t.indexOf("apagar") >= 0) {
    publishLuz("OFF"); publishBrillo(0); return true;
  }
  int b = extractNumber(t);
  if (b >= 0) {
    publishBrillo(b);
    publishLuz(b > 0 ? "ON" : "OFF");
    return true;
  }
  if (t.indexOf("enciende") >= 0 || t.indexOf("prende") >= 0 ||
      t.indexOf("encender") >= 0 || t.indexOf("maximo") >= 0) {
    publishLuz("ON"); publishBrillo(100); return true;
  }
  if (t.indexOf("minimo") >= 0) { publishBrillo(0); return true; }
  if (t.indexOf("medio") >= 0 || t.indexOf("mitad") >= 0) {
    publishLuz("ON"); publishBrillo(50); return true;
  }
  Serial.println("   (no reconoci un comando de brillo en la frase)");
  ultimaAccion = "no entendi el comando";
  return false;
}

// ============================================================================
//  8. MQTT (Adafruit IO)
// ============================================================================

void setupMqtt() {
  topicBrillo = cfg.aioUser + "/feeds/brillo";
  topicLuz    = cfg.aioUser + "/feeds/luz";
  mqtt       = new Adafruit_MQTT_Client(&mqttClient, AIO_SERVER, AIO_SERVERPORT,
                                        cfg.aioUser.c_str(), cfg.aioKey.c_str());
  feedBrillo = new Adafruit_MQTT_Publish(mqtt, topicBrillo.c_str());
  feedLuz    = new Adafruit_MQTT_Publish(mqtt, topicLuz.c_str());
}

void mqttConnect() {
  if (!mqtt || mqtt->connected()) return;
  if (cfg.aioUser.length() == 0 || cfg.aioKey.length() == 0) return;
  Serial.print("Conectando MQTT");
  int8_t ret;
  uint8_t intentos = 3;
  while ((ret = mqtt->connect()) != 0 && intentos--) {
    Serial.printf(" [%s]", mqtt->connectErrorString(ret));
    mqtt->disconnect();
    delay(1500);
  }
  Serial.println(mqtt->connected() ? " OK" : " (sin MQTT, seguire mostrando texto)");
}

// ============================================================================
//  9. PORTAL DE CONFIGURACION (modo AP + captive portal)
// ============================================================================

void handleRoot()  { server.send_P(200, "text/html", CONFIG_HTML); }

void handleGetConfig() {
  String j = "{";
  j += "\"ssid\":\"" + jsonEscape(cfg.ssid) + "\",";
  j += "\"aioUser\":\"" + jsonEscape(cfg.aioUser) + "\",";
  j += "\"wakeWord\":\"" + jsonEscape(cfg.wakeWord) + "\",";
  j += "\"requireWake\":" + String(cfg.requireWake ? "true" : "false") + ",";
  j += "\"hasPass\":" + String(cfg.pass.length() ? "true" : "false") + ",";
  j += "\"hasWit\":" + String(cfg.witToken.length() ? "true" : "false") + ",";
  j += "\"hasKey\":" + String(cfg.aioKey.length() ? "true" : "false") + ",";
  j += "\"passLen\":" + String(cfg.pass.length()) + ",";
  j += "\"connected\":" + String(WiFi.status() == WL_CONNECTED ? "true" : "false") + ",";
  j += "\"ip\":\"" + WiFi.localIP().toString() + "\",";
  j += "\"host\":\"" + String(HOSTNAME) + ".local\",";
  j += "\"lastFail\":\"" + jsonEscape(lastFail) + "\"";
  j += "}";
  server.send(200, "application/json", j);
}

// Estado de la prueba de conexion que se lanza al guardar (lo consulta la web).
void handleStatus() {
  String st = "idle";
  if (testState == TEST_PENDING) st = "connecting";
  else if (testState == TEST_OK)   st = "connected";
  else if (testState == TEST_FAIL) st = "failed";
  String j = "{\"state\":\"" + st + "\"";
  j += ",\"msg\":\"" + jsonEscape(testMessage) + "\"";
  j += ",\"ip\":\"" + jsonEscape(testIp) + "\"";
  j += ",\"host\":\"" + String(HOSTNAME) + ".local\"}";
  server.send(200, "application/json", j);
}

void handleScan() {
  int n = WiFi.scanNetworks();
  String j = "[";
  for (int i = 0; i < n; i++) {
    if (i) j += ",";
    j += "{\"s\":\"" + jsonEscape(WiFi.SSID(i)) + "\",\"r\":" + WiFi.RSSI(i) +
         ",\"e\":" + ((WiFi.encryptionType(i) == WIFI_AUTH_OPEN) ? "false" : "true") + "}";
  }
  j += "]";
  server.send(200, "application/json", j);
  WiFi.scanDelete();
}

void handleSave() {
  if (server.hasArg("ssid")) { cfg.ssid = server.arg("ssid"); cfg.ssid.trim(); }
  if (server.arg("pass").length()) { cfg.pass = server.arg("pass"); cfg.pass.trim(); }
  if (server.arg("wit").length())    { cfg.witToken = server.arg("wit"); cfg.witToken.trim(); }
  if (server.hasArg("aioUser")) { cfg.aioUser = server.arg("aioUser"); cfg.aioUser.trim(); }
  if (server.arg("aioKey").length()) { cfg.aioKey = server.arg("aioKey"); cfg.aioKey.trim(); }
  if (server.hasArg("wakeWord")) cfg.wakeWord = server.arg("wakeWord");
  cfg.requireWake = server.hasArg("requireWake");
  saveConfig();
  Serial.printf("Config guardada: SSID=\"%s\" (clave de %d caracteres)\n",
                cfg.ssid.c_str(), cfg.pass.length());

  if (mode == MODE_PORTAL) {
    // No reiniciamos a ciegas: probamos la red con el AP encendido para poder
    // decirle al usuario que paso exactamente.
    testState   = TEST_PENDING;
    testMessage = "Probando la red \"" + cfg.ssid + "\"...";
    testIp      = "";
    server.send(200, "application/json", "{\"ok\":true,\"testing\":true}");
  } else {
    server.send(200, "application/json", "{\"ok\":true,\"testing\":false}");
    delay(500);
    ESP.restart();
  }
}

// Que esta haciendo el asistente ahora mismo (lo consulta la web).
void handleEstado() {
  String j = "{\"estado\":\"" + String(estadoNombre(estado)) + "\"";
  j += ",\"texto\":\"" + jsonEscape(ultimoTexto) + "\"";
  j += ",\"accion\":\"" + jsonEscape(ultimaAccion) + "\"";
  j += ",\"wake\":\"" + jsonEscape(cfg.wakeWord) + "\"";
  j += ",\"reqWake\":" + String(cfg.requireWake ? "true" : "false");
  j += ",\"ruido\":" + String(nivelRuido);
  j += ",\"umbral\":" + String(umbralVoz);
  j += ",\"nivel\":" + String(nivelActual);
  j += ",\"audio\":" + String(ultimoAudioBytes);
  j += ",\"pico\":" + String(picoGrabacion);
  j += ",\"seg\":" + String(ultimoAudioBytes / 2.0f / SAMPLE_RATE, 1);
  j += ",\"ms\":" + String(ultimoMs) + "}";
  server.send(200, "application/json", j);
}

// Sirve la ultima grabacion como WAV para poder ESCUCHAR lo que oye la placa.
// Es la prueba definitiva del microfono: si aqui se te entiende, el problema
// no es el hardware.
void handleAudioWav() {
  if (ultimoAudioBytes == 0 || !audioBuf) {
    server.send(404, "text/plain", "Todavia no hay ninguna grabacion. Habla o pulsa Grabar.");
    return;
  }
  const uint32_t datos = ultimoAudioBytes;
  const uint32_t rate  = SAMPLE_RATE;
  uint8_t h[44];
  memcpy(h,      "RIFF", 4);
  uint32_t riff = datos + 36;           memcpy(h + 4,  &riff, 4);
  memcpy(h + 8,  "WAVEfmt ", 8);
  uint32_t fmtLen = 16;                 memcpy(h + 16, &fmtLen, 4);
  uint16_t pcm = 1, canales = 1;        memcpy(h + 20, &pcm, 2);
                                        memcpy(h + 22, &canales, 2);
  memcpy(h + 24, &rate, 4);
  uint32_t bytesPorSeg = rate * 2;      memcpy(h + 28, &bytesPorSeg, 4);
  uint16_t align = 2, bits = 16;        memcpy(h + 32, &align, 2);
                                        memcpy(h + 34, &bits, 2);
  memcpy(h + 36, "data", 4);            memcpy(h + 40, &datos, 4);

  // Safari (Mac/iPhone) exige soporte de rangos ("Range: bytes=a-b") para
  // reproducir <audio>; sin esto el reproductor se queda mudo. Tratamos
  // cabecera+datos como un unico "archivo" virtual de 'total' bytes.
  const uint32_t total = datos + 44;
  uint32_t desde = 0, hasta = total - 1;
  int code = 200;
  if (server.hasHeader("Range")) {
    String r = server.header("Range");
    if (r.startsWith("bytes=")) {
      r = r.substring(6);
      int guion = r.indexOf('-');
      if (guion >= 0) {
        desde = r.substring(0, guion).toInt();
        String fin = r.substring(guion + 1);
        if (fin.length()) hasta = fin.toInt();
        if (hasta >= total) hasta = total - 1;
        if (desde > hasta) { desde = 0; hasta = total - 1; }   // rango raro: todo
        code = 206;
      }
    }
  }

  server.sendHeader("Accept-Ranges", "bytes");
  server.sendHeader("Cache-Control", "no-store");
  if (code == 206)
    server.sendHeader("Content-Range",
                      "bytes " + String(desde) + "-" + String(hasta) + "/" + String(total));
  server.setContentLength(hasta - desde + 1);
  server.send(code, "audio/wav", "");

  // El audio vive en PSRAM; se copia a RAM interna antes de mandarlo por TCP
  // (enviar directamente desde PSRAM cuelga la descarga a mitad).
  static uint8_t tmp[2048];
  uint32_t pos = desde;
  while (pos <= hasta) {
    uint32_t n = 0;
    while (n < sizeof(tmp) && pos <= hasta) {
      tmp[n++] = (pos < 44) ? h[pos] : audioBuf[pos - 44];
      pos++;
    }
    server.sendContent((const char *)tmp, n);
    if (!server.client().connected()) break;   // el navegador se fue
  }
}

void handleEscuchar() { server.send_P(200, "text/html", ESCUCHAR_HTML); }

// Fuerza una grabacion sin tener que gritarle al microfono.
void handleGrabar() {
  grabarAhora = true;
  server.send(200, "application/json", "{\"ok\":true}");
}

void registerRoutes() {
  server.on("/", handleRoot);
  server.on("/audio.wav", handleAudioWav);
  server.on("/escuchar", handleEscuchar);
  server.on("/grabar", handleGrabar);
  // Sin esto el servidor descarta la cabecera Range y server.header("Range") sale vacio.
  static const char *cabeceras[] = { "Range" };
  server.collectHeaders(cabeceras, 1);
  server.on("/config", handleGetConfig);
  server.on("/status", handleStatus);
  server.on("/estado", handleEstado);
  server.on("/scan", handleScan);
  server.on("/save", HTTP_POST, handleSave);
  server.onNotFound(handleRoot);             // en portal: deteccion de portal cautivo
}

void startPortal() {
  mode = MODE_PORTAL;
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(AP_SSID);
  IPAddress ip = WiFi.softAPIP();
  Serial.printf("\n>>> PORTAL DE CONFIGURACION <<<\n");
  if (lastFail.length())
    Serial.printf("Motivo del ultimo fallo: %s\n", lastFail.c_str());
  Serial.printf("Conectate al WiFi \"%s\" y abre http://%s\n", AP_SSID, ip.toString().c_str());
  dns.start(53, "*", ip);                    // captive portal: cualquier dominio -> la placa
  registerRoutes();
  server.begin();
}

// ============================================================================
//  10. CONEXION A WIFI GUARDADO  (con diagnostico del motivo real del fallo)
// ============================================================================

volatile uint8_t lastReason = 0;      // codigo del ultimo WIFI_STA_DISCONNECTED

// Traduce el codigo de desconexion del ESP32 a algo entendible.
String reasonText(uint8_t r) {
  switch (r) {
    case WIFI_REASON_AUTH_EXPIRE:
    case WIFI_REASON_AUTH_FAIL:
    case WIFI_REASON_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
      return "Contrasena incorrecta (el router rechazo la clave)";
    case WIFI_REASON_NO_AP_FOUND:
      return "No se encontro la red (¿es de 5 GHz, esta oculta o muy lejos?)";
    case WIFI_REASON_ASSOC_FAIL:
    case WIFI_REASON_ASSOC_EXPIRE:
      return "El router rechazo la asociacion (¿filtro MAC o router lleno?)";
    case WIFI_REASON_BEACON_TIMEOUT:
    case WIFI_REASON_CONNECTION_FAIL:
      return "Senal debil o inestable: acerca la placa al router";
    case 0:  return "Sin respuesta del router (tiempo agotado)";
    default: return "Fallo de conexion";
  }
}

void onWiFiEvent(WiFiEvent_t ev, WiFiEventInfo_t info) {
  if (ev == ARDUINO_EVENT_WIFI_STA_DISCONNECTED)
    lastReason = info.wifi_sta_disconnected.reason;
}

// Busca el SSID objetivo entre las redes visibles. -1 si no aparece.
int findNetwork(const String &ssid) {
  int n = WiFi.scanNetworks(false, true);   // incluye redes ocultas
  int found = -1;
  for (int i = 0; i < n; i++) {
    if (WiFi.SSID(i) == ssid) {
      // Nos quedamos con la senal mas fuerte si el SSID se repite (repetidores).
      if (found < 0 || WiFi.RSSI(i) > WiFi.RSSI(found)) found = i;
    }
  }
  if (found >= 0)
    Serial.printf("Red \"%s\" visible: canal %d, %d dBm, seguridad %d\n",
                  ssid.c_str(), WiFi.channel(found), WiFi.RSSI(found),
                  (int)WiFi.encryptionType(found));
  else
    Serial.printf("Red \"%s\" NO aparece en el escaneo (%d redes vistas).\n", ssid.c_str(), n);
  return found;
}

// Intenta conectar. Deja 'lastFail' con el motivo si no lo consigue.
// keepAp = true mantiene el punto de acceso vivo (usado desde el portal).
bool tryConnect(uint32_t timeoutMs, bool keepAp) {
  if (cfg.ssid.length() == 0) { saveLastFail("No hay red configurada"); return false; }

  WiFi.persistent(false);
  WiFi.mode(keepAp ? WIFI_AP_STA : WIFI_STA);
  WiFi.setHostname(HOSTNAME);
  WiFi.setSleep(false);                       // mas estable para HTTPS/MQTT
  WiFi.setAutoReconnect(true);
  // Permite routers WPA/TKIP y modos mixtos WPA2/WPA3; sin esto el core
  // exige WPA2 puro y algunos routers domesticos fallan el handshake.
  WiFi.setMinSecurity(WIFI_AUTH_WPA_PSK);

  int idx = findNetwork(cfg.ssid);
  if (idx < 0) {
    WiFi.scanDelete();
    saveLastFail("No se encontro la red \"" + cfg.ssid +
                 "\". Recuerda que el ESP32 solo usa WiFi de 2.4 GHz, no 5 GHz.");
    Serial.println(lastFail);
    return false;
  }
  int32_t canal = WiFi.channel(idx);
  uint8_t bssid[6];
  memcpy(bssid, WiFi.BSSID(idx), 6);
  WiFi.scanDelete();

  for (int intento = 1; intento <= CONNECT_ATTEMPTS; intento++) {
    lastReason = 0;
    Serial.printf("Conectando a \"%s\" (intento %d/%d)", cfg.ssid.c_str(),
                  intento, CONNECT_ATTEMPTS);
    WiFi.disconnect(false, true);             // limpia credenciales viejas en RAM
    delay(200);
    WiFi.begin(cfg.ssid.c_str(), cfg.pass.c_str(), canal, bssid, true);

    uint32_t start = millis();
    while (WiFi.status() != WL_CONNECTED && (millis() - start) < timeoutMs) {
      if (keepAp) { dns.processNextRequest(); server.handleClient(); }
      delay(200);
      Serial.print(".");
    }
    if (WiFi.status() == WL_CONNECTED) {
      Serial.println(" OK");
      saveLastFail("");
      return true;
    }
    Serial.printf(" fallo (motivo %d: %s)\n", lastReason, reasonText(lastReason).c_str());
    // Contrasena mal: no tiene sentido reintentar.
    if (lastReason == WIFI_REASON_AUTH_FAIL ||
        lastReason == WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT) break;
  }

  saveLastFail(reasonText(lastReason) + " [codigo " + String(lastReason) + "]");
  WiFi.disconnect(false, true);
  return false;
}

// Publica el nombre http://vozagente.local en la red (Bonjour/mDNS).
void startMdns() {
  if (MDNS.begin(HOSTNAME)) {
    MDNS.addService("http", "tcp", 80);
    Serial.printf("Tambien accesible en http://%s.local\n", HOSTNAME);
  } else {
    Serial.println("Aviso: no se pudo iniciar mDNS.");
  }
}

// ============================================================================
//  11. SETUP / LOOP
// ============================================================================

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n=== Asistente de Voz ESP32-S3 ===");

  pinMode(BOOT_BTN_PIN, INPUT_PULLUP);
  setEstado(EST_PENSANDO);              // naranja mientras arranca

  audioBuf = (uint8_t *)ps_malloc(AUDIO_BUF_BYTES);
  if (!audioBuf) audioBuf = (uint8_t *)malloc(AUDIO_BUF_BYTES);
  if (!audioBuf) { Serial.println("ERROR: sin memoria para audio."); while (1) delay(1000); }

  if (!i2sInit()) { while (1) delay(1000); }
  loadConfig();
  WiFi.onEvent(onWiFiEvent);

  Serial.printf("Config: SSID=\"%s\" (pass: %d caracteres)\n", cfg.ssid.c_str(), cfg.pass.length());
  if (lastFail.length()) Serial.printf("Ultimo fallo guardado: %s\n", lastFail.c_str());

  if (tryConnect(CONNECT_TIMEOUT_MS, false)) {
    Serial.printf("WiFi OK. IP: %s\n", WiFi.localIP().toString().c_str());
    startMdns();
    setupMqtt();
    mqttConnect();
    registerRoutes();                 // servidor web tambien disponible en tu red
    server.begin();
    mode = MODE_RUN;
    Serial.printf("Config web disponible en http://%s\n", WiFi.localIP().toString().c_str());
    Serial.printf("Listo. Di \"%s\" y luego tu comando (ej: \"pon el brillo a 50\").\n",
                  cfg.requireWake ? cfg.wakeWord.c_str() : "(sin wake word)");
    Serial.println("Para reconfigurar, entra a la IP de arriba desde tu red.");
    Serial.println("LED: azul=reposo  verde=grabando  cyan=te escucho  naranja=procesando");
    Serial.println("Monitor serie: pulsa 'm' + Enter para probar el microfono, 'c' para recalibrar.");
    calibrarRuido(800);               // mide el ambiente donde este la placa
  } else {
    Serial.printf("No conecto: %s\n", lastFail.c_str());
    startPortal();
  }
}

// Ejecuta la prueba de conexion pedida desde el portal (con el AP encendido).
void runPendingTest() {
  testState = TEST_IDLE;                       // evita reentrar
  bool ok = tryConnect(CONNECT_TIMEOUT_MS, true);
  if (ok) {
    testIp      = WiFi.localIP().toString();
    testMessage = "Conectado a \"" + cfg.ssid + "\". Reiniciando para arrancar el asistente...";
    testState   = TEST_OK;
    restartAt   = millis() + RESTART_DELAY_MS;
    Serial.printf("Prueba OK. IP: %s\n", testIp.c_str());
  } else {
    testMessage = lastFail;
    testState   = TEST_FAIL;
    Serial.printf("Prueba fallida: %s\n", lastFail.c_str());
    // El AP sigue vivo para que el usuario corrija los datos.
    WiFi.mode(WIFI_AP_STA);
    WiFi.softAP(AP_SSID);
  }
}

// Cuanta voz real hace falta en la grabacion para molestarnos en subirla.
#define MIN_VOZ_MS  250

// Graba una frase, la transcribe y la muestra. Devuelve el texto crudo.
// Si lo grabado no tiene voz sostenida (un portazo, una silla), lo descarta
// aqui mismo en vez de gastar una peticion a wit.ai.
String capturarFrase(float maxSeconds) {
  setEstado(EST_GRABANDO);
  size_t bytes = recordUtterance(maxSeconds);
  size_t vozMs = muestrasVoz * 1000 / SAMPLE_RATE;

  // Una grabacion que pediste tu a mano nunca se descarta: la quieres oir.
  if (vozMs < MIN_VOZ_MS && !capturaManual) {
    Serial.printf("[RUIDO] descartado: solo %u ms de voz en %.1f s (disparo=%u, umbral=%u)\n",
                  (unsigned)vozMs, bytes / 2.0f / SAMPLE_RATE,
                  energiaDisparo, umbralVoz);
    return "";
  }

  setEstado(EST_PENSANDO);
  // El pico ideal esta entre 8000 y 25000. Muy bajo = wit.ai entiende peor.
  const char *consejo = picoGrabacion < 3000  ? "  <-- MUY BAJO: acercate o sube MIC_GAIN"
                      : picoGrabacion > 30000 ? "  <-- SATURA: baja MIC_GAIN"
                                              : "  (nivel bueno)";
  Serial.printf("[NIVEL] pico %d de 32767%s\n", (int)picoGrabacion, consejo);
  Serial.printf("[PENSANDO] enviando a wit.ai (%u ms de voz)...\n", (unsigned)vozMs);
  String texto = transcribe(audioBuf, bytes);
  Serial.printf("[OI] \"%s\"\n", texto.c_str());
  return texto;
}

void runVoiceLoop() {
  static uint32_t ultimoPing = 0;
  if (millis() - ultimoPing > 60000) {         // ping MQTT solo cada minuto
    ultimoPing = millis();
    mqttConnect();
    if (mqtt && mqtt->connected()) mqtt->ping();
  }

  setEstado(EST_REPOSO);
  if (!waitForVoice(0)) return;                // 1) esperar voz (offline, gratis)

  uint32_t t0 = millis();
  Serial.println("\n---------------------------------------------");
  Serial.println(capturaManual ? "[GRABANDO] grabacion manual, habla..."
                               : "[GRABANDO] te escucho...");

  // 2) Grabamos wake word + orden de un tiron y hacemos UNA sola peticion.
  //    Antes eran dos viajes a wit.ai (uno para la wake word y otro para la
  //    orden), que es lo que hacia todo tan lento.
  String texto = capturarFrase(MAX_UTTERANCE_S);
  bool eraManual = capturaManual;
  capturaManual  = false;
  ultimoTexto = texto;
  if (eraManual) {
    protegidoHasta = millis() + 30000;        // 30 s para escucharla con calma
    Serial.printf("Escucha lo grabado en http://%s/audio.wav (guardada 30 s)\n",
                  WiFi.localIP().toString().c_str());
  }

  if (texto.length() == 0) {
    // Descartado por ruido: vuelve a reposo sin marcar error (ya se avisó arriba).
    if (muestrasVoz * 1000 / SAMPLE_RATE < MIN_VOZ_MS) return;
    Serial.println("[NADA] no se entendio audio (¿hablaste muy lejos del microfono?)");
    ultimaAccion = "no se entendio el audio";
    setEstado(EST_ERROR); delay(400);
    return;
  }

  String orden = texto;

  if (cfg.requireWake) {                       // 3) exigir la palabra de activacion
    String norm = normalizar(texto);
    String wake = normalizar(cfg.wakeWord);
    int fin = buscarWake(norm, wake);
    if (fin < 0) {
      Serial.printf("[IGNORADO] no dijiste \"%s\"\n", cfg.wakeWord.c_str());
      ultimaAccion = "sin palabra de activacion";
      return;                                  // vuelve a reposo sin molestar
    }
    Serial.printf("** \"%s\" DETECTADA **\n", cfg.wakeWord.c_str());
    orden = norm.substring(fin);
    orden.trim();

    // Si solo dijiste la wake word, entramos en modo escucha y esperamos la orden.
    if (orden.length() == 0) {
      setEstado(EST_ESCUCHA);
      Serial.println("[ESCUCHANDO] dime que quieres (tienes 6 s)...");
      if (!waitForVoice(LISTEN_TIMEOUT_MS)) {
        Serial.println("[TIMEOUT] no dijiste nada.");
        ultimaAccion = "no dijiste la orden";
        setEstado(EST_ERROR); delay(400);
        return;
      }
      Serial.println("[GRABANDO] te escucho...");
      orden = capturarFrase(MAX_UTTERANCE_S);
      ultimoTexto = texto + " | " + orden;
    }
  }

  Serial.printf("[COMANDO] \"%s\"\n", orden.c_str());   // 4) ejecutar
  bool ok = orden.length() > 0 && handleCommand(orden);
  ultimoMs = millis() - t0;
  Serial.printf("[%s] ciclo completo en %.1f s\n", ok ? "LISTO" : "SIN ACCION", ultimoMs / 1000.0f);
  setEstado(ok ? EST_OK : EST_ERROR);
  delay(600);                                  // deja ver el color del resultado
}

void loop() {
  if (mode == MODE_PORTAL) {
    dns.processNextRequest();
    server.handleClient();
    if (testState == TEST_PENDING) runPendingTest();
    if (restartAt && millis() > restartAt) ESP.restart();
    return;
  }
  // En marcha: si se cae el WiFi, reconectamos en vez de quedarnos colgados.
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi caido, reconectando...");
    if (!tryConnect(CONNECT_TIMEOUT_MS, false)) { delay(5000); return; }
    Serial.printf("WiFi restablecido. IP: %s\n", WiFi.localIP().toString().c_str());
    startMdns();
  }
  runVoiceLoop();
}
