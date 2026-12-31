// ============================================================================
//  command_engine.cpp  (v3)
// ----------------------------------------------------------------------------
//  Novedades respecto a v2:
//   - varias ordenes en una frase: "prende el bombillo y apaga el motor",
//     "enciende la luz y ponla al 50" (la 2a hereda el dispositivo),
//     "apaga la luz y el motor" (la 2a hereda el verbo)
//   - pronombres pegados al verbo: apagala, enciendeme, subelo, bajale...
//   - vocabulario coloquial: ilumina, alumbra, dale, quita, mata, a tope,
//     mas fuerte, mas suave, un poco mas/menos...
//   - plurales y grupos: "apaga las luces", "abre todas las cortinas"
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
  // encender
  { "enciende", IN_ON }, { "encender", IN_ON }, { "encended", IN_ON }, { "prende", IN_ON },
  { "prender", IN_ON },  { "prendan", IN_ON },  { "activa", IN_ON },   { "activar", IN_ON },
  { "conecta", IN_ON },  { "ilumina", IN_ON },  { "iluminar", IN_ON }, { "alumbra", IN_ON },
  { "alumbrar", IN_ON }, { "dale", IN_ON },     { "arranca", IN_ON },  { "arrancar", IN_ON },
  { "inicia", IN_ON },   { "encendido", IN_ON },
  // apagar
  { "apaga", IN_OFF },   { "apagar", IN_OFF },  { "apagad", IN_OFF },  { "apaguen", IN_OFF },
  { "desactiva", IN_OFF }, { "desconecta", IN_OFF }, { "quita", IN_OFF }, { "quitar", IN_OFF },
  { "mata", IN_OFF },    { "corta", IN_OFF },   { "apagado", IN_OFF }, { "detiene", IN_STOP },
  // cortina
  { "abre", IN_OPEN },   { "abrir", IN_OPEN },  { "abran", IN_OPEN },  { "levanta", IN_OPEN },
  { "cierra", IN_CLOSE },{ "cerrar", IN_CLOSE },{ "cierren", IN_CLOSE },
  // parar
  { "deten", IN_STOP },  { "detente", IN_STOP },{ "para", IN_STOP },   { "parar", IN_STOP },
  { "stop", IN_STOP },   { "detener", IN_STOP },{ "frena", IN_STOP },
  // subir / bajar
  { "sube", IN_INC },    { "subir", IN_INC },   { "aumenta", IN_INC }, { "aumentar", IN_INC },
  { "incrementa", IN_INC }, { "fuerte", IN_INC },
  { "baja", IN_DEC },    { "bajar", IN_DEC },   { "disminuye", IN_DEC }, { "reduce", IN_DEC },
  { "atenua", IN_DEC },  { "oscurece", IN_DEC },{ "suave", IN_DEC },   { "suaviza", IN_DEC },
  // poner / cambiar
  { "pon", IN_SET_LEVEL }, { "poner", IN_SET_LEVEL }, { "cambia", IN_SET_LEVEL },
  { "cambiar", IN_SET_LEVEL }, { "coloca", IN_SET_LEVEL }, { "ajusta", IN_SET_LEVEL },
  { "deja", IN_SET_LEVEL }, { "establece", IN_SET_LEVEL }, { "fija", IN_SET_LEVEL },
  { "configura", IN_SET_LEVEL },
  // direccion / alternar
  { "invierte", IN_DIRECTION }, { "reversa", IN_DIRECTION }, { "gira", IN_DIRECTION },
  { "alterna", IN_TOGGLE }, { "cambia de estado", IN_TOGGLE },
};

// Sufijos de pronombre que se pegan al verbo: apagaLA, enciendeME, subeLO...
static const char *SUFIJOS[] = { "melas", "melos", "mela", "melo", "las", "los", "les", "nos",
                                 "me", "la", "lo", "le", "te", "se" };

// Alias de tipo, singular y plural.
struct Alias { const char *w; uint8_t tiposMask; bool plural; };
#define TM(t) (1 << (t))
#define LUCES (TM(DT_LED) | TM(DT_BULB) | TM(DT_RGB) | TM(DT_STRIP))
static const Alias ALIAS[] = {
  { "luz", LUCES, false },        { "luces", LUCES, true },
  { "lampara", LUCES, false },    { "lamparas", LUCES, true },
  { "bombillo", TM(DT_BULB), false }, { "bombillos", TM(DT_BULB), true },
  { "bombilla", TM(DT_BULB), false }, { "bombillas", TM(DT_BULB), true },
  { "foco", TM(DT_BULB), false }, { "focos", TM(DT_BULB), true },
  { "led", TM(DT_LED) | TM(DT_RGB) | TM(DT_STRIP), false }, { "leds", TM(DT_LED) | TM(DT_RGB) | TM(DT_STRIP), true },
  { "rgb", TM(DT_RGB) | TM(DT_STRIP), false },
  { "tira", TM(DT_STRIP), false }, { "tiras", TM(DT_STRIP), true },
  { "cortina", TM(DT_CURTAIN), false }, { "cortinas", TM(DT_CURTAIN), true },
  { "persiana", TM(DT_CURTAIN), false }, { "persianas", TM(DT_CURTAIN), true },
  { "motor", TM(DT_MOTOR), false }, { "motores", TM(DT_MOTOR), true },
  { "ventilador", TM(DT_MOTOR), false }, { "ventiladores", TM(DT_MOTOR), true },
  { "abanico", TM(DT_MOTOR), false },
};

static const char *STOPW[] = { "la", "el", "los", "las", "de", "del", "al", "a", "en", "un", "una",
  "y", "e", "que", "por", "ciento", "favor", "mi", "tu", "su", "lo", "le", "me", "ya", "ahora",
  "un", "poco", "mas", "menos", "alexa", "casita", "computadora", "oye", "hey" };

// Palabras de numero: para no partir "setenta y cinco" por la "y".
static const char *DECENAS[] = { "veinte", "treinta", "cuarenta", "cincuenta", "sesenta", "setenta", "ochenta", "noventa" };

bool esStop(const String &w) { for (auto s : STOPW) if (w == s) return true; return false; }
bool esDecena(const String &w) { for (auto s : DECENAS) if (w == s) return true; return false; }

int partir(const String &t, String *out, int max) {
  int n = 0, ini = 0;
  while (ini < (int)t.length() && n < max) {
    int fin = t.indexOf(' ', ini); if (fin < 0) fin = t.length();
    if (fin > ini) out[n++] = t.substring(ini, fin);
    ini = fin + 1;
  }
  return n;
}

Intent verbo(const String &w) {
  for (auto &v : VOCAB) if (w == v.w) return v.in;
  return IN_NONE;
}

// "apagala" -> "apaga" si el resto es un verbo conocido.
String quitarPronombre(const String &w) {
  if (verbo(w) != IN_NONE) return w;
  for (auto s : SUFIJOS) {
    size_t ls = strlen(s);
    if (w.length() > ls + 2 && w.endsWith(s)) {
      String base = w.substring(0, w.length() - ls);
      if (verbo(base) != IN_NONE) return base;
      // "enciendeme" / "prendemela": el verbo puede acabar en e
      if (verbo(base + "e") != IN_NONE) return base + "e";
    }
  }
  return w;
}

uint8_t capRequerida(Intent in) {
  switch (in) {
    case IN_SET_COLOR:  return CAP_COLOR;
    case IN_OPEN: case IN_CLOSE: return CAP_POSITION;
    case IN_DIRECTION:  return CAP_DIRECTION;
    case IN_INC: case IN_DEC: case IN_SET_LEVEL: return CAP_BRIGHTNESS | CAP_POSITION | CAP_SPEED;
    default: return 0;
  }
}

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
    if (!a.plural && (a.tiposMask & TM(d.type)))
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

bool ejecutar(Device &d, Intent in, int num, int colorIdx, CmdResult &r) {
  r.dispositivo = d.name; r.devId = d.id; r.intencion = nombreIntent(in);
  bool ok = false;
  switch (in) {
    case IN_ON:
      ok = Devices::setPower(d, true);
      if (ok && num >= 0 && (d.caps & CAP_BRIGHTNESS)) { Devices::setBrightness(d, num); r.parametro = String(num) + "%"; }
      if (ok && colorIdx >= 0 && (d.caps & CAP_COLOR)) { const ColorDef &c = COLORES[colorIdx]; Devices::setColor(d, c.r, c.g, c.b); r.parametro += String(r.parametro.length() ? " " : "") + c.nombre; }
      break;
    case IN_OFF:    ok = Devices::setPower(d, false); break;
    case IN_TOGGLE: ok = Devices::setPower(d, !d.on); r.intencion = d.on ? "encender" : "apagar"; break;
    case IN_STOP:   ok = Devices::stop(d); break;
    case IN_OPEN:   ok = Devices::setPosition(d, num >= 0 ? num : 100); r.parametro = String(num >= 0 ? num : 100) + "%"; break;
    case IN_CLOSE:  ok = Devices::setPosition(d, num >= 0 ? (100 - num) : 0); r.parametro = String(num >= 0 ? 100 - num : 0) + "%"; break;
    case IN_SET_COLOR: {
      const ColorDef &c = COLORES[colorIdx];
      ok = Devices::setColor(d, c.r, c.g, c.b);
      r.parametro = String(c.nombre) + " (" + c.r + "," + c.g + "," + c.b + ")";
      if (ok && num >= 0 && (d.caps & CAP_BRIGHTNESS)) { Devices::setBrightness(d, num); r.parametro += " al " + String(num) + "%"; }
      break;
    }
    case IN_SET_LEVEL: case IN_INC: case IN_DEC: {
      int actual = (d.caps & CAP_BRIGHTNESS) ? d.brightness : (d.caps & CAP_POSITION) ? d.position : d.speed;
      int paso = (num >= 0) ? num : 20;
      int nuevo = num;
      if (in == IN_INC) nuevo = actual + paso;
      if (in == IN_DEC) nuevo = actual - paso;
      if (nuevo < 0 && in == IN_SET_LEVEL) { r.mensaje = "Necesito un porcentaje, por ejemplo \"al 50%\""; return false; }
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

// Contexto compartido entre clausulas de la misma frase.
struct Ctx { Intent ultimaIntent = IN_NONE; int ultimoDev = -1; };

// Interpreta y ejecuta UNA clausula. Devuelve el resultado parcial.
CmdResult clausula(const String &t, Ctx &ctx) {
  CmdResult r; r.texto = t;
  String w[24]; int nw = partir(t, w, 24);
  if (nw == 0) { r.mensaje = "vacio"; return r; }
  for (int i = 0; i < nw; i++) w[i] = quitarPronombre(w[i]);

  // --- entidades ---
  int num = numeroEnTexto(t);
  bool tope = tienePalabra(t, "maximo") || tienePalabra(t, "tope") || tienePalabra(t, "full") ||
              (tienePalabra(t, "todo") && (tienePalabra(t, "brillo") || tienePalabra(t, "lo")));
  if (tope) num = 100;
  if (tienePalabra(t, "minimo")) num = 0;
  if (tienePalabra(t, "medio") || tienePalabra(t, "mitad")) num = 50;
  bool unPoco = tienePalabra(t, "poco") || tienePalabra(t, "poquito");
  int colorIdx = buscarColor(t);
  bool todos = tienePalabra(t, "todo") || tienePalabra(t, "todos") || tienePalabra(t, "todas");

  // --- intencion ---
  Intent in = IN_NONE;
  for (int i = 0; i < nw && in == IN_NONE; i++) in = verbo(w[i]);
  // "mas luz" / "menos luz" / "mas fuerte" / "mas suave"
  if (in == IN_NONE && tienePalabra(t, "mas"))   in = IN_INC;
  if (in == IN_NONE && tienePalabra(t, "menos")) in = IN_DEC;
  if (in == IN_NONE && colorIdx >= 0) in = IN_SET_COLOR;
  if (in == IN_SET_LEVEL && colorIdx >= 0) in = IN_SET_COLOR;
  if (in == IN_INC && num >= 0 && !unPoco) { /* "sube al 80" = poner a 80 */ in = IN_SET_LEVEL; }
  if (in == IN_NONE && num >= 0) in = IN_SET_LEVEL;
  if (in == IN_NONE) in = ctx.ultimaIntent;                    // "apaga la luz y el motor"
  if (in == IN_NONE) { r.mensaje = "No entendi que hacer con \"" + t + "\""; return r; }
  if (unPoco && (in == IN_INC || in == IN_DEC) && num < 0) num = 10;
  r.entendido = true;
  r.intencion = nombreIntent(in);
  uint8_t capReq = capRequerida(in);

  if (Devices::count() == 0) { r.mensaje = "No hay dispositivos configurados"; return r; }

  // --- grupo: "todo", "todas las luces", "los motores" ---
  // v5: con un plural ("todas las luces") el grupo es ese tipo; "todo" solo, todos.
  // Antes "todas las luces" encendia tambien el ventilador y abria la cortina.
  uint8_t grupoMask = 0;
  for (auto &a : ALIAS) if (a.plural) for (int k = 0; k < nw; k++) if (w[k] == a.w) grupoMask |= a.tiposMask;
  if (todos && grupoMask == 0) grupoMask = 0xFF;
  if (grupoMask) {
    int n = 0; String nombres;
    for (uint8_t i = 0; i < Devices::count(); i++) {
      Device &d = *Devices::get(i);
      if (!(grupoMask & TM(d.type))) continue;
      if (capReq && !(d.caps & capReq)) continue;
      CmdResult tmp;
      if (ejecutar(d, in, num, colorIdx, tmp)) { n++; nombres += (nombres.length() ? ", " : "") + String(d.name); }
    }
    r.ok = n > 0;
    r.dispositivo = n ? nombres : "ninguno";
    r.mensaje = r.ok ? String(nombreIntent(in)) + " -> " + nombres : "Ningun dispositivo del grupo puede hacer eso";
    ctx.ultimaIntent = in;
    return r;
  }

  // --- dispositivo concreto ---
  // v5: tambien se puntuan los que NO pueden hacerlo. Si el que mejor encaja
  // por nombre no puede, se dice; antes se elegia otro que si podia ("pon el
  // bombillo del cuarto al 50" cambiaba la luz de la sala).
  int mejor = -1, mejorScore = 0, empate = 0, candidatosCap = 0, ultimoCap = -1;
  int noPuede = -1, noPuedeScore = 0;
  for (uint8_t i = 0; i < Devices::count(); i++) {
    Device &d = *Devices::get(i);
    bool cumple = (capReq == 0) || (d.caps & capReq);
    if (cumple) { candidatosCap++; ultimoCap = i; }
    int s = puntuar(d, w, nw);
    if (!cumple) { if (s > noPuedeScore) { noPuedeScore = s; noPuede = i; } continue; }
    if (s > mejorScore) { mejorScore = s; mejor = i; empate = 0; }
    else if (s == mejorScore && s > 0) empate++;
  }
  if (noPuede >= 0 && noPuedeScore > mejorScore) {
    r.dispositivo = Devices::get(noPuede)->name;
    r.mensaje = String("\"") + Devices::get(noPuede)->name + "\" no puede hacer eso";
    return r;
  }
  if (mejor < 0) {
    if (ctx.ultimoDev >= 0) mejor = ctx.ultimoDev;             // "enciende la luz y ponla al 50"
    else if (candidatosCap == 1) mejor = ultimoCap;
    else if (candidatosCap == 0) { r.mensaje = "Ningun dispositivo puede hacer eso"; return r; }
    else { r.mensaje = "No entendi el dispositivo. Di su nombre, por ejemplo \"" + String(Devices::get(0)->name) + "\""; return r; }
  } else if (empate > 0) {
    r.mensaje = "Hay varios dispositivos que encajan; di el nombre completo";
    return r;
  }

  Device &d = *Devices::get(mejor);
  if (in == IN_INC && (d.caps & CAP_POSITION) && !(d.caps & CAP_BRIGHTNESS)) in = IN_OPEN;
  if (in == IN_DEC && (d.caps & CAP_POSITION) && !(d.caps & CAP_BRIGHTNESS)) in = IN_CLOSE;

  r.ok = ejecutar(d, in, num, colorIdx, r);
  if (r.ok) r.mensaje = String(d.name) + ": " + r.intencion + (r.parametro.length() ? " " + r.parametro : "");
  ctx.ultimaIntent = in; ctx.ultimoDev = mejor;
  return r;
}

// Divide la frase en clausulas por "y", ",", "luego", "despues", "tambien",
// sin romper numeros como "setenta y cinco".
int separar(const String &t, String *out, int max) {
  String w[32]; int nw = partir(t, w, 32);
  int n = 0; String actual;
  for (int i = 0; i < nw; i++) {
    bool sep = false;
    if (w[i] == "y" || w[i] == "e") sep = !(i > 0 && esDecena(w[i - 1]));
    else if (w[i] == "luego" || w[i] == "despues" || w[i] == "tambien" || w[i] == "ademas" || w[i] == "ademas") sep = true;
    if (sep) { if (actual.length() && n < max) out[n++] = actual; actual = ""; continue; }
    actual += (actual.length() ? " " : "") + w[i];
  }
  if (actual.length() && n < max) out[n++] = actual;
  return n;
}

} // namespace

// ---------------------------------------------------------------------------
namespace CommandEngine {

CmdResult run(const String &texto, const char *origen) {
  CmdResult r;
  r.texto = texto; r.origen = origen; r.ms = millis();
  // La coma tambien separa ordenes: "enciende la sala, apaga el cuarto".
  String t = texto; t.replace(",", " y "); t.replace(";", " y ");
  t = normalizar(t);
  if (t.length() == 0) { r.mensaje = "No escuche nada"; recordar(r); return r; }

  String partes[4]; int np = separar(t, partes, 4);
  if (np == 0) { r.mensaje = "No escuche nada"; recordar(r); return r; }

  Ctx ctx; int oks = 0; String mensajes;
  for (int i = 0; i < np; i++) {
    CmdResult p = clausula(partes[i], ctx);
    p.texto = partes[i]; p.origen = origen; p.ms = r.ms;
    if (np > 1) recordar(p);                                  // cada parte en el historial
    if (p.ok) oks++;
    if (p.entendido) r.entendido = true;
    mensajes += (mensajes.length() ? " · " : "") + p.mensaje;
    if (i == 0 || p.ok) { r.dispositivo = p.dispositivo; r.intencion = p.intencion; r.parametro = p.parametro; r.devId = p.devId; }
  }
  r.ok = oks == np;
  r.mensaje = mensajes;
  if (np > 1) { r.dispositivo = String(oks) + "/" + np + " ordenes"; r.intencion = "varias"; r.parametro = ""; }
  Serial.printf("[cmd] %s %s\n", r.ok ? "OK " : "ERR", r.mensaje.c_str());
  if (np == 1) recordar(r);
  return r;
}

#ifndef HOST_TEST   /* en el PC no hay ArduinoJson de verdad (test/host/shim) */
void historyToJson(JsonArray a) {
  for (int i = 0; i < histN; i++) {
    const CmdResult &r = historial[(histHead - 1 - i + STATUS_HISTORY) % STATUS_HISTORY];
    JsonObject o = a.add<JsonObject>();
    o["ok"] = r.ok; o["texto"] = r.texto; o["dispositivo"] = r.dispositivo; o["devId"] = r.devId;
    o["intencion"] = r.intencion; o["parametro"] = r.parametro; o["mensaje"] = r.mensaje;
    o["hace"] = (millis() - r.ms) / 1000; o["origen"] = r.origen;
  }
}
#endif

const CmdResult *last() {
  if (!histN) return nullptr;
  return &historial[(histHead - 1 + STATUS_HISTORY) % STATUS_HISTORY];
}

} // namespace CommandEngine
