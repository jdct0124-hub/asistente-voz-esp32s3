// ============================================================================
//  devices.cpp - Registro de dispositivos, GPIO/PWM y persistencia (LittleFS)
// ============================================================================
#include "devices.h"
#include "gpio_map.h"
#include <LittleFS.h>
#include <driver/gpio.h>

// Que pines necesita cada tipo y para que. El orden de pins[] sigue este.
const DevTypeInfo DEV_TYPES[DT__N] = {
  // key       label          n  roles                          permitidas                                  por defecto                 pwm
  { "led",     "LED",         1, { "salida", "", "", "" },       CAP_POWER | CAP_BRIGHTNESS,                 CAP_POWER,                   { true,  false, false, false } },
  { "bulb",    "Bombillo",    1, { "salida", "", "", "" },       CAP_POWER | CAP_BRIGHTNESS,                 CAP_POWER | CAP_BRIGHTNESS,  { true,  false, false, false } },
  { "rgb",     "LED RGB",     3, { "rojo", "verde", "azul", "" },CAP_POWER | CAP_BRIGHTNESS | CAP_COLOR,     CAP_POWER | CAP_BRIGHTNESS | CAP_COLOR, { true, true, true, false } },
  { "strip",   "Tira RGB",    3, { "rojo", "verde", "azul", "" },CAP_POWER | CAP_BRIGHTNESS | CAP_COLOR,     CAP_POWER | CAP_BRIGHTNESS | CAP_COLOR, { true, true, true, false } },
  { "motor",   "Motor",       2, { "PWM / enable", "direccion", "", "" }, CAP_POWER | CAP_SPEED | CAP_DIRECTION, CAP_POWER | CAP_SPEED,  { true,  false, false, false } },
  { "curtain", "Cortina",     2, { "abrir", "cerrar", "", "" }, CAP_POWER | CAP_POSITION,                   CAP_POWER | CAP_POSITION,    { false, false, false, false } },
  { "custom",  "Personalizado",4,{ "salida", "direccion", "extra 1", "extra 2" },
                                 CAP_POWER | CAP_BRIGHTNESS | CAP_COLOR | CAP_SPEED | CAP_DIRECTION | CAP_POSITION,
                                 CAP_POWER,                   { true,  false, true,  true  } },
};

namespace {

Device   devs[MAX_DEVICES];
uint8_t  nDevs   = 0;
uint8_t  nextId  = 1;
bool     ledcUsed[LEDC_MAX_CHANNELS] = { false };
bool     dirty   = false;
uint32_t dirtyAt = 0;
Devices::Observador observador = nullptr;

// Cambio de estado: guardado diferido + aviso (MQTT).
void changed(const Device &d) {
  Devices::markDirty();
  if (observador) observador(d);
}

// ---------------------------------------------------------------------------
//  LEDC / GPIO
// ---------------------------------------------------------------------------
int allocLedc() {
  for (int c = 0; c < LEDC_MAX_CHANNELS; c++)
    if (!ledcUsed[c]) { ledcUsed[c] = true; return c; }
  return -1;
}

// Cuantos canales PWM necesita un dispositivo con este tipo/caps.
int pwmNeeded(DevType t, uint8_t caps) {
  const DevTypeInfo &ti = DEV_TYPES[t];
  bool quierePwm = caps & (CAP_BRIGHTNESS | CAP_SPEED | CAP_COLOR);
  if (!quierePwm) return 0;
  int n = 0;
  for (int i = 0; i < ti.nPins; i++) if (ti.pwmPins[i]) n++;
  return n;
}

// --- PWM: la API de LEDC cambio entre el core 2.x y el 3.x ------------------
#if ESP_ARDUINO_VERSION_MAJOR >= 3
static void pwmAttach(int pin, int ch)  { ledcAttachChannel(pin, PWM_FREQ_HZ, PWM_RESOLUTION, ch); }
static void pwmWrite(int pin, int, int duty) { ledcWrite(pin, duty); }      // 3.x escribe por pin
static void pwmDetach(int pin)          { ledcDetach(pin); }
#else
static void pwmAttach(int pin, int ch)  { ledcSetup(ch, PWM_FREQ_HZ, PWM_RESOLUTION); ledcAttachPin(pin, ch); }
static void pwmWrite(int, int ch, int duty) { ledcWrite(ch, duty); }        // 2.x escribe por canal
static void pwmDetach(int pin)          { ledcDetachPin(pin); }
#endif

void writeOut(const Device &d, int idx, int duty255) {
  if (d.pins[idx] < 0) return;
  if (d.invert) duty255 = 255 - duty255;
  if (d.ledc[idx] >= 0) pwmWrite(d.pins[idx], d.ledc[idx], duty255);
  else digitalWrite(d.pins[idx], duty255 >= 128 ? HIGH : LOW);
}

// Configura los GPIO de un dispositivo (salida digital o canal PWM).
bool attachHardware(Device &d, String &err) {
  const DevTypeInfo &ti = DEV_TYPES[d.type];
  bool quierePwm = d.caps & (CAP_BRIGHTNESS | CAP_SPEED | CAP_COLOR);
  for (int i = 0; i < MAX_PINS_PER_DEV; i++) {
    d.ledc[i] = -1;
    if (d.pins[i] < 0) continue;
    // v5: el nivel de reposo ANTES de hacerlo salida. Antes pinMode iba primero
    // y un rele activo en bajo se activaba un instante en cada arranque.
    // (digitalWrite no escribe en un pin que aun no es GPIO: core 3.x)
    gpio_set_level((gpio_num_t)d.pins[i], d.invert ? 1 : 0);
    pinMode(d.pins[i], OUTPUT);
    if (quierePwm && ti.pwmPins[i]) {
      int ch = allocLedc();
      if (ch < 0) { err = "No quedan canales PWM libres (el ESP32-S3 tiene 8)"; return false; }
      pwmAttach(d.pins[i], ch);
      d.ledc[i] = ch;
    }
    writeOut(d, i, 0);
  }
  return true;
}

void detachHardware(Device &d) {
  for (int i = 0; i < MAX_PINS_PER_DEV; i++) {
    if (d.pins[i] < 0) continue;
    writeOut(d, i, 0);
    if (d.ledc[i] >= 0) { pwmDetach(d.pins[i]); ledcUsed[d.ledc[i]] = false; d.ledc[i] = -1; }
    pinMode(d.pins[i], INPUT);
  }
}

// Lleva el estado logico del dispositivo a los pines.
void applyHardware(Device &d) {
  switch (d.type) {
    case DT_LED: case DT_BULB: case DT_CUSTOM: {
      int duty = d.on ? ((d.caps & CAP_BRIGHTNESS) ? d.brightness * 255 / 100 : 255) : 0;
      if (d.type == DT_CUSTOM && (d.caps & CAP_SPEED)) duty = d.on ? d.speed * 255 / 100 : 0;
      writeOut(d, 0, duty);
      if (d.caps & CAP_DIRECTION) writeOut(d, 1, d.dir ? 255 : 0);
      break;
    }
    case DT_RGB: case DT_STRIP: {
      int bri = (d.caps & CAP_BRIGHTNESS) ? d.brightness : 100;
      writeOut(d, 0, d.on ? d.r * bri / 100 : 0);
      writeOut(d, 1, d.on ? d.g * bri / 100 : 0);
      writeOut(d, 2, d.on ? d.b * bri / 100 : 0);
      break;
    }
    case DT_MOTOR: {
      int duty = d.on ? ((d.caps & CAP_SPEED) ? d.speed * 255 / 100 : 255) : 0;
      writeOut(d, 0, duty);
      writeOut(d, 1, d.dir ? 255 : 0);
      break;
    }
    case DT_CURTAIN:
      // La cortina se mueve por tiempo: lo gestiona Devices::loop().
      break;
    default: break;
  }
}

// ---------------------------------------------------------------------------
//  Validacion
// ---------------------------------------------------------------------------
int typeFromKey(const char *k) {
  if (!k) return -1;
  for (int i = 0; i < DT__N; i++) if (strcmp(DEV_TYPES[i].key, k) == 0) return i;
  return -1;
}

// Rellena 'out' desde JSON y valida. 'selfId' = id que se esta editando (0 = alta).
bool parseDevice(JsonObjectConst j, uint8_t selfId, Device &out, String &err) {
  // nombre
  const char *name = j["name"] | "";
  String n = String(name); n.trim();
  if (n.length() == 0)                 { err = "El nombre no puede estar vacio"; return false; }
  if (n.length() >= DEVICE_NAME_LEN)   { err = "Nombre demasiado largo (max 23)"; return false; }
  for (uint8_t i = 0; i < nDevs; i++)
    if (devs[i].id != selfId && n.equalsIgnoreCase(devs[i].name)) { err = "Ya existe un dispositivo con ese nombre"; return false; }
  strlcpy(out.name, n.c_str(), DEVICE_NAME_LEN);

  // tipo
  int t = typeFromKey(j["type"] | (const char *)nullptr);
  if (t < 0) { err = "Tipo de dispositivo no valido"; return false; }
  out.type = (DevType)t;
  const DevTypeInfo &ti = DEV_TYPES[t];

  // capacidades
  uint8_t caps = j["caps"] | ti.capsDefault;
  if (caps == 0)                { err = "Elige al menos una capacidad"; return false; }
  if (caps & ~ti.capsAllowed)   { err = "Capacidad no permitida para este tipo"; return false; }
  out.caps = caps;
  out.invert = j["invert"] | false;
  out.restore = j["restore"] | false;
  out.curtainStopAt = 0;

  // pines
  for (int i = 0; i < MAX_PINS_PER_DEV; i++) out.pins[i] = -1;
  JsonArrayConst pa = j["pins"].as<JsonArrayConst>();
  int dados = 0;
  for (JsonVariantConst v : pa) {
    if (dados >= MAX_PINS_PER_DEV) break;
    out.pins[dados++] = v.as<int>();
  }
  int necesarios = (out.type == DT_CUSTOM) ? 1 : ti.nPins;
  for (int i = 0; i < necesarios; i++)
    if (out.pins[i] < 0) { err = String("Falta el pin \"") + ti.pinRoles[i] + "\""; return false; }
  for (int i = 0; i < MAX_PINS_PER_DEV; i++) {
    int p = out.pins[i];
    if (p < 0) continue;
    if (i >= ti.nPins) { err = "Demasiados pines para este tipo"; return false; }
    if (!gpioAsignable(p)) {
      const GpioInfo *g = gpioInfo(p);
      err = "GPIO " + String(p) + " no se puede usar" + (g && g->nota[0] ? String(" (") + g->nota + ")" : "");
      return false;
    }
    for (int k = 0; k < i; k++) if (out.pins[k] == p) { err = "GPIO " + String(p) + " repetido"; return false; }
    for (uint8_t d = 0; d < nDevs; d++) {
      if (devs[d].id == selfId) continue;
      for (int k = 0; k < MAX_PINS_PER_DEV; k++)
        if (devs[d].pins[k] == p) { err = "GPIO " + String(p) + " ya lo usa \"" + devs[d].name + "\""; return false; }
    }
  }

  // presupuesto PWM
  int usados = 0;
  for (uint8_t d = 0; d < nDevs; d++)
    if (devs[d].id != selfId) usados += pwmNeeded(devs[d].type, devs[d].caps);
  if (usados + pwmNeeded(out.type, out.caps) > LEDC_MAX_CHANNELS) {
    err = "Sin canales PWM: el ESP32-S3 tiene 8 y ya hay " + String(usados) + " en uso";
    return false;
  }
  return true;
}

// ---------------------------------------------------------------------------
//  Persistencia (LittleFS, un solo JSON, escritura diferida y atomica)
// ---------------------------------------------------------------------------
void save() {
  JsonDocument doc;
  doc["v"] = 1;
  doc["next"] = nextId;
  JsonArray arr = doc["devices"].to<JsonArray>();
  for (uint8_t i = 0; i < nDevs; i++) {
    const Device &d = devs[i];
    JsonObject o = arr.add<JsonObject>();
    o["id"] = d.id; o["name"] = d.name; o["type"] = DEV_TYPES[d.type].key;
    o["caps"] = d.caps; o["invert"] = d.invert; o["restore"] = d.restore;
    JsonArray p = o["pins"].to<JsonArray>();
    for (int k = 0; k < MAX_PINS_PER_DEV; k++) p.add(d.pins[k]);
    JsonObject s = o["state"].to<JsonObject>();
    s["on"] = d.on; s["bri"] = d.brightness; s["r"] = d.r; s["g"] = d.g; s["b"] = d.b;
    s["pos"] = d.position; s["spd"] = d.speed; s["dir"] = d.dir;
  }
  File f = LittleFS.open(String(DEVICES_FILE) + ".tmp", "w");
  if (!f) { Serial.println("[dev] no se pudo escribir devices.json"); return; }
  serializeJson(doc, f);
  f.close();
  LittleFS.remove(DEVICES_FILE);
  LittleFS.rename(String(DEVICES_FILE) + ".tmp", DEVICES_FILE);
  Serial.printf("[dev] guardados %u dispositivos\n", nDevs);
}

void load(bool seguro) {
  File f = LittleFS.open(DEVICES_FILE, "r");
  if (!f) { Serial.println("[dev] sin devices.json (primer arranque)"); return; }
  JsonDocument doc;
  DeserializationError e = deserializeJson(doc, f);
  f.close();
  if (e) { Serial.printf("[dev] devices.json corrupto (%s); se ignora\n", e.c_str()); return; }
  nextId = doc["next"] | 1;
  for (JsonObjectConst o : doc["devices"].as<JsonArrayConst>()) {
    if (nDevs >= MAX_DEVICES) break;
    Device d = {};
    String err;
    if (!parseDevice(o, 0, d, err)) { Serial.printf("[dev] descartado \"%s\": %s\n", o["name"] | "?", err.c_str()); continue; }
    d.id = o["id"] | nextId++;
    JsonObjectConst s = o["state"];
    d.on = s["on"] | false; d.brightness = s["bri"] | 100;
    d.r = s["r"] | 255; d.g = s["g"] | 255; d.b = s["b"] | 255;
    d.position = s["pos"] | 0; d.speed = s["spd"] | 100; d.dir = s["dir"] | false;
    // v5: tras un corte de luz, apagado salvo que el equipo pida "ultimo estado"
    // (un calefactor o una bomba no deben volver a encenderse solos).
    if (!d.restore || seguro) d.on = d.type == DT_CURTAIN ? d.on : false;
    devs[nDevs] = d;
    if (!attachHardware(devs[nDevs], err)) { Serial.printf("[dev] \"%s\": %s\n", d.name, err.c_str()); continue; }
    applyHardware(devs[nDevs]);
    nDevs++;
  }
  Serial.printf("[dev] cargados %u dispositivos\n", nDevs);
}

} // namespace

// ---------------------------------------------------------------------------
//  API publica
// ---------------------------------------------------------------------------
namespace Devices {

void begin(bool seguro) {
  if (!LittleFS.begin(true)) Serial.println("[dev] LittleFS no disponible");
  load(seguro);
}

void onChange(Observador o) { observador = o; }

int level(const Device &d) {
  if (d.caps & CAP_BRIGHTNESS) return d.brightness;
  if (d.caps & CAP_POSITION) return d.position;
  if (d.caps & CAP_SPEED) return d.speed;
  return -1;
}

void markDirty() { dirty = true; dirtyAt = millis(); }

void loop() {
  uint32_t now = millis();
  if (dirty && now - dirtyAt > SAVE_DEBOUNCE_MS) { dirty = false; save(); }
  // Cortinas: parar el motor cuando se cumple el tiempo de recorrido.
  for (uint8_t i = 0; i < nDevs; i++) {
    Device &d = devs[i];
    if (d.type == DT_CURTAIN && d.curtainStopAt && now >= d.curtainStopAt) {
      writeOut(d, 0, 0); writeOut(d, 1, 0);
      d.curtainStopAt = 0;
    }
  }
}

uint8_t count() { return nDevs; }
Device *get(uint8_t idx) { return idx < nDevs ? &devs[idx] : nullptr; }
Device *byId(uint8_t id) {
  for (uint8_t i = 0; i < nDevs; i++) if (devs[i].id == id) return &devs[i];
  return nullptr;
}

uint8_t create(JsonObjectConst j, String &err) {
  if (nDevs >= MAX_DEVICES) { err = "Maximo de dispositivos alcanzado (" + String(MAX_DEVICES) + ")"; return 0; }
  Device d = {};
  if (!parseDevice(j, 0, d, err)) return 0;
  d.id = nextId++;
  d.brightness = 100; d.r = d.g = d.b = 255; d.speed = 100;
  if (!attachHardware(d, err)) { detachHardware(d); return 0; }
  devs[nDevs++] = d;
  markDirty();
  return d.id;
}

bool update(uint8_t id, JsonObjectConst j, String &err) {
  Device *cur = byId(id);
  if (!cur) { err = "Dispositivo no encontrado"; return false; }
  Device nuevo = {};
  if (!parseDevice(j, id, nuevo, err)) return false;
  // Conserva id y estado; reconfigura pines.
  nuevo.id = id;
  nuevo.on = cur->on; nuevo.brightness = cur->brightness;
  nuevo.r = cur->r; nuevo.g = cur->g; nuevo.b = cur->b;
  nuevo.position = cur->position; nuevo.speed = cur->speed; nuevo.dir = cur->dir;
  detachHardware(*cur);
  if (!attachHardware(nuevo, err)) {
    detachHardware(nuevo);
    String e2; attachHardware(*cur, e2);          // vuelve a dejar el anterior como estaba
    applyHardware(*cur);
    return false;
  }
  *cur = nuevo;
  applyHardware(*cur);
  markDirty();
  return true;
}

bool remove(uint8_t id) {
  for (uint8_t i = 0; i < nDevs; i++) {
    if (devs[i].id != id) continue;
    detachHardware(devs[i]);                      // libera GPIO y canales PWM
    for (uint8_t k = i; k + 1 < nDevs; k++) devs[k] = devs[k + 1];
    nDevs--;
    markDirty();
    return true;
  }
  return false;
}

bool setPower(Device &d, bool on) {
  if (!(d.caps & CAP_POWER) && d.type != DT_CURTAIN) return false;
  if (d.type == DT_CURTAIN) return setPosition(d, on ? 100 : 0);
  d.on = on;
  applyHardware(d); changed(d);
  return true;
}

bool setBrightness(Device &d, int pct) {
  if (!(d.caps & CAP_BRIGHTNESS)) return false;
  d.brightness = constrain(pct, 0, 100);
  d.on = d.brightness > 0;
  applyHardware(d); changed(d);
  return true;
}

bool setColor(Device &d, uint8_t r, uint8_t g, uint8_t b) {
  if (!(d.caps & CAP_COLOR)) return false;
  d.r = r; d.g = g; d.b = b; d.on = true;
  applyHardware(d); changed(d);
  return true;
}

bool setPosition(Device &d, int pct) {
  if (!(d.caps & CAP_POSITION)) return false;
  pct = constrain(pct, 0, 100);
  int delta = pct - d.position;
  if (delta == 0) { stop(d); changed(d); return true; }
  // Recorrido completo ~10 s (relés abrir/cerrar). Se mueve por tiempo.
  const uint32_t travelMs = 10000;
  uint32_t ms = (uint32_t)abs(delta) * travelMs / 100;
  writeOut(d, 0, delta > 0 ? 255 : 0);            // abrir
  writeOut(d, 1, delta < 0 ? 255 : 0);            // cerrar
  d.curtainStopAt = millis() + ms;
  d.position = pct; d.on = pct > 0;
  changed(d);
  return true;
}

bool setSpeed(Device &d, int pct) {
  if (!(d.caps & CAP_SPEED)) return false;
  d.speed = constrain(pct, 0, 100);
  d.on = d.speed > 0;
  applyHardware(d); changed(d);
  return true;
}

bool setDirection(Device &d, bool dir) {
  if (!(d.caps & CAP_DIRECTION)) return false;
  d.dir = dir;
  applyHardware(d); changed(d);
  return true;
}

bool stop(Device &d) {
  if (d.type == DT_CURTAIN) { writeOut(d, 0, 0); writeOut(d, 1, 0); d.curtainStopAt = 0; return true; }
  return setPower(d, false);
}

const char *typeKey(DevType t) { return DEV_TYPES[t].key; }

const char *capsToString(uint8_t caps, char *buf, size_t n) {
  buf[0] = 0;
  const char *names[] = { "power", "brightness", "color", "speed", "direction", "position" };
  for (int i = 0; i < 6; i++) if (caps & (1 << i)) { if (buf[0]) strlcat(buf, ",", n); strlcat(buf, names[i], n); }
  return buf;
}

void toJson(const Device &d, JsonObject o) {
  o["id"] = d.id; o["name"] = d.name; o["type"] = DEV_TYPES[d.type].key;
  o["caps"] = d.caps; o["invert"] = d.invert; o["restore"] = d.restore;
  JsonArray p = o["pins"].to<JsonArray>();
  for (int k = 0; k < MAX_PINS_PER_DEV; k++) if (d.pins[k] >= 0) p.add(d.pins[k]);
  JsonObject s = o["state"].to<JsonObject>();
  s["on"] = d.on; s["bri"] = d.brightness; s["r"] = d.r; s["g"] = d.g; s["b"] = d.b;
  s["pos"] = d.position; s["spd"] = d.speed; s["dir"] = d.dir;
  s["moving"] = d.curtainStopAt != 0;
}

void gpioToJson(JsonArray a) {
  for (size_t i = 0; i < GPIO_TABLA_N; i++) {
    const GpioInfo &g = GPIO_TABLA[i];
    JsonObject o = a.add<JsonObject>();
    o["pin"] = g.pin; o["clase"] = (int)g.clase; o["nota"] = g.nota;
    for (uint8_t d = 0; d < nDevs; d++)
      for (int k = 0; k < MAX_PINS_PER_DEV; k++)
        if (devs[d].pins[k] == g.pin) {
          o["usado"] = devs[d].name; o["rol"] = DEV_TYPES[devs[d].type].pinRoles[k]; o["devId"] = devs[d].id;
        }
  }
}

int pwmChannelsUsed() {
  int n = 0;
  for (int c = 0; c < LEDC_MAX_CHANNELS; c++) if (ledcUsed[c]) n++;
  return n;
}

int pwmNeeded(DevType t, uint8_t caps) { return ::pwmNeeded(t, caps); }

int names(const char **out, int max) {
  int n = 0;
  for (uint8_t i = 0; i < nDevs && n < max; i++) out[n++] = devs[i].name;
  return n;
}

} // namespace Devices
