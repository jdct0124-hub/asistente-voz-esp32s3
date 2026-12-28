// ============================================================================
//  command_engine.cpp
// ============================================================================
#include "command_engine.h"
#include "devices.h"
#include "colors.h"
#include "text_utils.h"

namespace {

CmdResult historial[STATUS_HISTORY];
uint8_t   histN = 0, histHead = 0;

void recordar(const CmdResult &r) {
  historial[histHead] = r;
  histHead = (histHead + 1) % STATUS_HISTORY;
  if (histN < STATUS_HISTORY) histN++;
}

// --- Vocabulario ---------------------------------------------------------------
struct Palabra { const char *w; Intent in; };
static const Palabra VOCAB[] = {
  { "enciende", IN_ON }, { "encender", IN_ON }, { "encended", IN_ON }, { "prende", IN_ON },
  { "prender", IN_ON },  { "activa", IN_ON },   { "activar", IN_ON },  { "conecta", IN_ON },
  { "apaga", IN_OFF },   { "apagar", IN_OFF },  { "apagad", IN_OFF },  { "desactiva", IN_OFF },
  { "desconecta", IN_OFF },
  { "abre", IN_OPEN },   { "abrir", IN_OPEN },  { "abrelas", IN_OPEN }, { "levanta", IN_OPEN },
  { "cierra", IN_CLOSE },{ "cerrar", IN_CLOSE },{ "cierralas", IN_CLOSE },
  { "deten", IN_STOP },  { "detente", IN_STOP },{ "para", IN_STOP },   { "parar", IN_STOP },
  { "stop", IN_STOP },   { "detener", IN_STOP },
  { "sube", IN_INC },    { "subir", IN_INC },   { "aumenta", IN_INC }, { "aumentar", IN_INC },
  { "mas", IN_INC },     { "incrementa", IN_INC },
  { "baja", IN_DEC },    { "bajar", IN_DEC },   { "disminuye", IN_DEC }, { "reduce", IN_DEC },
  { "menos", IN_DEC },   { "atenua", IN_DEC },
  { "pon", IN_SET_LEVEL }, { "ponla", IN_SET_LEVEL }, { "ponlo", IN_SET_LEVEL }, { "poner", IN_SET_LEVEL },
  { "cambia", IN_SET_LEVEL }, { "cambiar", IN_SET_LEVEL }, { "coloca", IN_SET_LEVEL },
  { "ajusta", IN_SET_LEVEL }, { "deja", IN_SET_LEVEL }, { "establece", IN_SET_LEVEL },
  { "invierte", IN_DIRECTION }, { "reversa", IN_DIRECTION }, { "gira", IN_DIRECTION },
  { "alterna", IN_TOGGLE }, { "cambia de estado", IN_TOGGLE },
};

// Alias de tipo: si el usuario dice "la luz" y hay un bombillo, cuenta.
struct Alias { const char *w; uint8_t tiposMask; };
#define TM(t) (1 << (t))
static const Alias ALIAS[] = {
  { "luz",        TM(DT_LED) | TM(DT_BULB) | TM(DT_RGB) | TM(DT_STRIP) },
  { "luces",      TM(DT_LED) | TM(DT_BULB) | TM(DT_RGB) | TM(DT_STRIP) },
  { "lampara",    TM(DT_BULB) | TM(DT_RGB) | TM(DT_LED) },
  { "bombillo",   TM(DT_BULB) }, { "bombilla", TM(DT_BULB) }, { "foco", TM(DT_BULB) },
  { "led",        TM(DT_LED) | TM(DT_RGB) | TM(DT_STRIP) },
  { "leds",       TM(DT_LED) | TM(DT_RGB) | TM(DT_STRIP) },
  { "rgb",        TM(DT_RGB) | TM(DT_STRIP) },
  { "tira",       TM(DT_STRIP) },
  { "cortina",    TM(DT_CURTAIN) }, { "cortinas", TM(DT_CURTAIN) }, { "persiana", TM(DT_CURTAIN) },
  { "motor",      TM(DT_MOTOR) },   { "ventilador", TM(DT_MOTOR) }, { "abanico", TM(DT_MOTOR) },
};

static const char *STOP[] = { "la", "el", "los", "las", "de", "del", "al", "a", "en", "un", "una",
  "y", "que", "por", "ciento", "favor", "casita", "computadora", "mi", "tu", "su", "lo", "le" };

bool esStop(const String &w) {
  for (auto s : STOP) if (w == s) return true;
  return false;
}

// Divide en palabras (maximo 24).
int partir(const String &t, String *out, int max) {
  int n = 0, ini = 0;
  while (ini < (int)t.length() && n < max) {
    int fin = t.indexOf(' ', ini); if (fin < 0) fin = t.length();
    if (fin > ini) out[n++] = t.substring(ini, fin);
    ini = fin + 1;
  }
  return n;
}

uint8_t capRequerida(Intent in) {
  switch (in) {
    case IN_SET_COLOR:  return CAP_COLOR;
    case IN_OPEN: case IN_CLOSE: return CAP_POSITION;
    case IN_DIRECTION:  return CAP_DIRECTION;
    case IN_INC: case IN_DEC: case IN_SET_LEVEL: return CAP_BRIGHTNESS | CAP_POSITION | CAP_SPEED;
    default: return 0;                     // on/off/stop: cualquiera
  }
}

// Puntua cuanto encaja un dispositivo con las palabras dichas.
int puntuar(const Device &d, String *w, int nw) {
  int score = 0;
  String nombre = normalizar(String(d.name));
  String nw2[6]; int nn = partir(nombre, nw2, 6);
  for (int i = 0; i < nn; i++) {
    if (esStop(nw2[i]) || nw2[i].length() < 2) continue;
    for (int k = 0; k < nw; k++) {
      if (w[k] == nw2[i]) { score += 3; break; }
      if (nw2[i].length() >= 4 && distancia(w[k], nw2[i]) <= 1) { score += 2; break; }
    }
  }
  for (auto &a : ALIAS)
    if (a.tiposMask & TM(d.type))
      for (int k = 0; k < nw; k++) if (w[k] == a.w) { score += 1; break; }
  return score;
}

const char *nombreIntent(Intent in) {
  switch (in) {
    case IN_ON: return "encender";     case IN_OFF: return "apagar";
    case IN_SET_LEVEL: return "nivel"; case IN_INC: return "subir";
    case IN_DEC: return "bajar";       case IN_SET_COLOR: return "color";
    case IN_OPEN: return "abrir";      case IN_CLOSE: return "cerrar";
    case IN_STOP: return "detener";    case IN_DIRECTION: return "direccion";
    case IN_TOGGLE: return "alternar"; default: return "?";
  }
}

// Ejecuta una intencion sobre un dispositivo concreto.
bool ejecutar(Device &d, Intent in, int num, int colorIdx, CmdResult &r) {
  r.dispositivo = d.name; r.devId = d.id; r.intencion = nombreIntent(in);
  bool ok = false;
  switch (in) {
    case IN_ON:
      ok = Devices::setPower(d, true);
      if (ok && num >= 0 && (d.caps & CAP_BRIGHTNESS)) { Devices::setBrightness(d, num); r.parametro = String(num) + "%"; }
      if (ok && colorIdx >= 0 && (d.caps & CAP_COLOR)) { const ColorDef &c = COLORES[colorIdx]; Devices::setColor(d, c.r, c.g, c.b); r.parametro += String(r.parametro.length() ? " " : "") + c.nombre; }
      break;
    case IN_OFF:   ok = Devices::setPower(d, false); break;
    case IN_TOGGLE: ok = Devices::setPower(d, !d.on); r.intencion = d.on ? "encender" : "apagar"; break;
    case IN_STOP:  ok = Devices::stop(d); break;
    case IN_OPEN:  ok = Devices::setPosition(d, num >= 0 ? num : 100); r.parametro = String(num >= 0 ? num : 100) + "%"; break;
    case IN_CLOSE: ok = Devices::setPosition(d, num >= 0 ? (100 - num) : 0); r.parametro = String(num >= 0 ? 100 - num : 0) + "%"; break;
    case IN_SET_COLOR: {
      const ColorDef &c = COLORES[colorIdx];
      ok = Devices::setColor(d, c.r, c.g, c.b);
      r.parametro = String(c.nombre) + " (" + c.r + "," + c.g + "," + c.b + ")";
      if (ok && num >= 0 && (d.caps & CAP_BRIGHTNESS)) { Devices::setBrightness(d, num); r.parametro += " al " + String(num) + "%"; }
      break;
    }
    case IN_SET_LEVEL: case IN_INC: case IN_DEC: {
      int actual = (d.caps & CAP_BRIGHTNESS) ? d.brightness : (d.caps & CAP_POSITION) ? d.position : d.speed;
      int nuevo = num;
      if (in == IN_INC) nuevo = (num >= 0 ? actual + num : actual + 20);
      if (in == IN_DEC) nuevo = (num >= 0 ? actual - num : actual - 20);
      if (nuevo < 0) { r.mensaje = "Necesito un porcentaje, por ejemplo \"al 50%\""; return false; }
      nuevo = constrain(nuevo, 0, 100);
      if (d.caps & CAP_BRIGHTNESS)    { ok = Devices::setBrightness(d, nuevo); r.intencion = "brillo"; }
      else if (d.caps & CAP_POSITION) { ok = Devices::setPosition(d, nuevo);   r.intencion = "posicion"; }
      else if (d.caps & CAP_SPEED)    { ok = Devices::setSpeed(d, nuevo);      r.intencion = "velocidad"; }
      r.parametro = String(nuevo) + "%";
      break;
    }
    case IN_DIRECTION: ok = Devices::setDirection(d, !d.dir); r.parametro = d.dir ? "reversa" : "adelante"; break;
    default: break;
  }
  if (!ok && r.mensaje.length() == 0) r.mensaje = String("\"") + d.name + "\" no puede hacer eso";
  return ok;
}

} // namespace

// ---------------------------------------------------------------------------
namespace CommandEngine {

CmdResult run(const String &texto, const char *origen) {
  CmdResult r;
  r.texto = texto; r.origen = origen; r.ms = millis();
  String t = normalizar(texto);
  String w[24]; int nw = partir(t, w, 24);
  if (nw == 0) { r.mensaje = "No escuche nada"; recordar(r); return r; }

  // --- entidades ---
  int num = numeroEnTexto(t);
  if (tienePalabra(t, "maximo") || tienePalabra(t, "todo") && tienePalabra(t, "brillo")) num = 100;
  if (tienePalabra(t, "minimo")) num = 0;
  if (tienePalabra(t, "medio") || tienePalabra(t, "mitad")) num = 50;
  int colorIdx = buscarColor(t);
  bool todos = tienePalabra(t, "todo") || tienePalabra(t, "todos") || tienePalabra(t, "todas");

  // --- intencion ---
  Intent in = IN_NONE;
  for (auto &v : VOCAB) { if (tienePalabra(t, v.w)) { in = v.in; break; } }
  if (in == IN_NONE && colorIdx >= 0) in = IN_SET_COLOR;
  if (in == IN_SET_LEVEL && colorIdx >= 0) in = IN_SET_COLOR;
  if (in == IN_NONE && num >= 0) in = IN_SET_LEVEL;
  if (in == IN_NONE) { r.mensaje = "No entendi que quieres hacer (enciende, apaga, pon al 50%, color azul...)"; recordar(r); return r; }
  r.entendido = true;
  r.intencion = nombreIntent(in);

  // "sube/baja" sobre una cortina significa abrir/cerrar, no brillo: se decide
  // despues de elegir el dispositivo.
  uint8_t capReq = capRequerida(in);

  // --- dispositivo ---
  if (Devices::count() == 0) { r.mensaje = "No hay dispositivos configurados. Agrega uno desde la web."; recordar(r); return r; }

  if (todos && (in == IN_ON || in == IN_OFF)) {
    int n = 0;
    for (uint8_t i = 0; i < Devices::count(); i++) { Device &d = *Devices::get(i); if (Devices::setPower(d, in == IN_ON)) n++; }
    r.ok = n > 0; r.dispositivo = "todos (" + String(n) + ")";
    r.mensaje = String(in == IN_ON ? "Encendidos " : "Apagados ") + n + " dispositivos";
    recordar(r); return r;
  }

  int mejor = -1, mejorScore = 0, empate = 0, candidatosCap = 0, ultimoCap = -1;
  for (uint8_t i = 0; i < Devices::count(); i++) {
    Device &d = *Devices::get(i);
    bool cumple = (capReq == 0) || (d.caps & capReq);
    if (cumple) { candidatosCap++; ultimoCap = i; }
    int s = puntuar(d, w, nw);
    if (!cumple) s = 0;                       // no puede hacer lo pedido: fuera
    if (s > mejorScore) { mejorScore = s; mejor = i; empate = 0; }
    else if (s == mejorScore && s > 0) empate++;
  }
  if (mejor < 0) {
    // Nadie coincide por nombre: si solo uno puede hacerlo, es ese.
    if (candidatosCap == 1) mejor = ultimoCap;
    else if (candidatosCap == 0) { r.mensaje = "Ningun dispositivo puede hacer eso"; recordar(r); return r; }
    else { r.mensaje = "No entendi el dispositivo. Di su nombre, por ejemplo \"" + String(Devices::get(0)->name) + "\""; recordar(r); return r; }
  } else if (empate > 0) {
    r.mensaje = "Hay varios dispositivos que encajan; di el nombre completo";
    recordar(r); return r;
  }

  Device &d = *Devices::get(mejor);
  if (in == IN_INC && (d.caps & CAP_POSITION) && !(d.caps & CAP_BRIGHTNESS)) in = IN_OPEN;
  if (in == IN_DEC && (d.caps & CAP_POSITION) && !(d.caps & CAP_BRIGHTNESS)) in = IN_CLOSE;

  r.ok = ejecutar(d, in, num, colorIdx, r);
  if (r.ok) {
    r.mensaje = String(d.name) + ": " + r.intencion + (r.parametro.length() ? " " + r.parametro : "");
    Serial.printf("[cmd] OK  %s\n", r.mensaje.c_str());
  } else {
    Serial.printf("[cmd] ERR %s\n", r.mensaje.c_str());
  }
  recordar(r);
  return r;
}

void historyToJson(JsonArray a) {
  for (int i = 0; i < histN; i++) {
    const CmdResult &r = historial[(histHead - 1 - i + STATUS_HISTORY) % STATUS_HISTORY];
    JsonObject o = a.add<JsonObject>();
    o["ok"] = r.ok; o["texto"] = r.texto; o["dispositivo"] = r.dispositivo; o["devId"] = r.devId;
    o["intencion"] = r.intencion; o["parametro"] = r.parametro; o["mensaje"] = r.mensaje;
    o["hace"] = (millis() - r.ms) / 1000; o["origen"] = r.origen;
  }
}

const CmdResult *last() {
  if (!histN) return nullptr;
  return &historial[(histHead - 1 + STATUS_HISTORY) % STATUS_HISTORY];
}

} // namespace CommandEngine
