#!/usr/bin/env python3
"""Ejemplos sinteticos de domotica para entrenar al asistente "Jarvis".

Cada ejemplo es una casa inventada (2 a 6 dispositivos con nombre y tipo) y
una conversacion de 1 a 5 turnos. El modelo ve:

    <d> Lampara:tira, Motor uno:motor          (dispositivos: nombre:tipo)
    <e> Lampara                                (encendidos antes del turno)
    <u> esta muy oscuro                        (lo que transcribio wit.ai)
    <b> <c> enciende Lampara y pon Lampara al 100

Si la respuesta empieza por <c> es una ORDEN en el lenguaje que ya entiende
command_engine del asistente v3 (verbos fijos + nombre exacto del
dispositivo + numero en cifras + color de colors.h, unidas con " y "). Si no,
es una frase para el usuario (pregunta de aclaracion, estado o charla).

Lo que aprende y las reglas no saben hacer:
  - frases indirectas: "tengo calor", "no veo nada", "me voy a dormir"
  - referirse a un dispositivo por tipo, sala o con tildes ("la lampara del salon")
  - pronombres entre turnos: "enciende la luz" ... "ahora ponla en azul"
  - "apaga todo menos la sala", "apaga lo que este encendido"
  - preguntar cual si hay varios iguales, y decir que no existe si no esta
  - responder si algo esta encendido
"""
import random
import unicodedata

# Tipos tal como los escribe el firmware en <d> (DevType -> palabra)
TIPOS = ["luz", "bombillo", "rgb", "tira", "motor", "cortina", "otro"]
LUCES = {"luz", "bombillo", "rgb", "tira"}
COLOR_OK = {"rgb", "tira"}
BRILLO_OK = {"luz", "bombillo", "rgb", "tira"}

SALAS = ["sala", "cocina", "cuarto", "comedor", "baño", "garaje", "entrada", "patio", "oficina",
         "estudio", "pasillo", "terraza", "habitacion", "salon", "jardin"]

NOMBRES = {  # nombres tipicos que pone la gente al crear el dispositivo
    "luz": ["Luz {s}", "Luz {s}", "Lampara {s}", "Led {s}", "Luz", "Lampara", "Led escritorio", "Luz techo",
            "Luz principal", "Lampara mesa", "Foco {s}", "Aplique {s}"],
    "bombillo": ["Bombillo", "Bombillo {s}", "Foco", "Foco {s}", "Bombilla {s}", "Lampara de pie", "Luz {s}"],
    "rgb": ["Lampara", "RGB {s}", "Led RGB", "Lampara color", "Luz ambiente", "Lampara {s}"],
    "tira": ["Tira {s}", "Tira LED", "Tira cama", "Tira tele", "Tira", "Neon {s}", "Luz ambiente"],
    "motor": ["Ventilador", "Ventilador {s}", "Motor uno", "Motor", "Abanico", "Extractor {s}", "Ventilador techo",
              "Bomba agua", "Motor dos"],
    "cortina": ["Cortina {s}", "Cortina", "Persiana", "Persiana {s}", "Estor {s}", "Toldo"],
    "otro": ["Calefactor", "Cafetera", "Riego", "Enchufe {s}", "Humidificador", "Radio", "Timbre", "Bomba"],
}

COLORES = ["rojo", "azul", "verde", "amarillo", "naranja", "morado", "violeta", "rosa", "blanco", "cian",
           "turquesa", "fucsia", "magenta", "lila", "celeste", "dorado", "ambar", "blanco calido", "blanco frio",
           "azul claro", "verde claro", "rosa fuerte", "azul marino", "lavanda", "coral", "esmeralda", "lima"]
# como lo puede decir la persona (con tildes) -> como lo entiende colors.h
COLOR_DICHO = {"ambar": ["ámbar"], "blanco calido": ["blanco cálido"], "blanco frio": ["blanco frío"],
               "cian": ["cian", "cyan"], "morado": ["morado", "púrpura"], "rosa": ["rosa", "rosado"]}

NUM_PALABRA = {10: "diez", 20: "veinte", 25: "veinticinco", 30: "treinta", 40: "cuarenta", 50: "cincuenta",
               60: "sesenta", 70: "setenta", 75: "setenta y cinco", 80: "ochenta", 90: "noventa", 100: "cien"}


def sin_tildes(s):
    return "".join(c for c in unicodedata.normalize("NFD", s) if unicodedata.category(c) != "Mn")


def con_tildes(s):
    """El usuario (y wit.ai) escribe 'lámpara', el dispositivo se llama 'Lampara'."""
    for a, b in [("lampara", "lámpara"), ("salon", "salón"), ("habitacion", "habitación"), ("jardin", "jardín"),
                 ("bano", "baño")]:
        s = s.replace(a, b)
    return s


def articulo(palabra):
    p = sin_tildes(palabra.lower().split()[0])
    if p in ("luz", "persiana", "cortina", "lampara", "tira", "bombilla", "bomba", "radio", "cafetera",
             "calefaccion", "estor", "neon") and p not in ("estor", "neon"):
        return "la"
    if p.endswith("a") and p not in ("toldo",):
        return "la"
    return "el"


class Dispositivo:
    def __init__(self, nombre, tipo):
        self.nombre, self.tipo = nombre, tipo
        self.on = False
        n = sin_tildes(nombre.lower())
        self.sala = next((s for s in SALAS if s in n.split()), None)

    @property
    def palabra(self):
        """Como se le llama por su tipo."""
        n = sin_tildes(self.nombre.lower())
        for w in ("ventilador", "abanico", "extractor", "persiana", "cortina", "toldo", "estor", "tira", "lampara",
                  "foco", "bombillo", "bombilla", "calefactor", "cafetera", "riego", "radio", "motor", "bomba",
                  "enchufe", "humidificador", "timbre", "neon"):
            if w in n.split():
                return w
        return "luz" if self.tipo in LUCES else self.tipo


def casa(r):
    n = r.choice([1, 2, 2, 3, 3, 3, 4, 4, 5, 6])
    devs, usados = [], set()
    tipos = r.choices(TIPOS, weights=[22, 14, 10, 14, 18, 12, 8], k=n)
    for t in tipos:
        for _ in range(8):
            nombre = r.choice(NOMBRES[t]).replace("{s}", r.choice(SALAS))
            nombre = nombre[0].upper() + nombre[1:]
            if sin_tildes(nombre.lower()) not in usados:
                usados.add(sin_tildes(nombre.lower()))
                devs.append(Dispositivo(nombre, t))
                break
    for d in devs:
        d.on = r.random() < 0.35
    return devs


def lista_d(devs):
    return ", ".join(f"{d.nombre}:{d.tipo}" for d in devs)


def lista_e(devs):
    on = [d.nombre for d in devs if d.on]
    return ", ".join(on) if on else "nada"


def ruido(s, r):
    """wit.ai devuelve frases limpias con tildes; a veces se teclea a mano."""
    if r.random() < 0.5:
        s = s[0].upper() + s[1:]
    if r.random() < 0.2:
        s = sin_tildes(s)
    if r.random() < 0.12:
        s = s + r.choice([".", "!", " por favor", ", porfa", " Jarvis", ", gracias"])
    if r.random() < 0.15:
        s = r.choice(["Jarvis, ", "Oye, ", "Por favor ", "Jarvis ", "Eh, ", "A ver, "]) + s[0].lower() + s[1:]
    if r.random() < 0.03 and len(s) > 6:
        i = r.randrange(2, len(s) - 2)
        if s[i].isalpha():
            s = s[:i] + s[i + 1:]
    return s


def numero_dicho(n, r):
    x = r.random()
    if x < 0.45:
        return f"{n}%" if r.random() < 0.5 else f"{n}"
    if x < 0.65:
        return f"{n} por ciento"
    if n in NUM_PALABRA:
        return NUM_PALABRA[n] + (" por ciento" if r.random() < 0.4 else "")
    return str(n)


class Escena:
    def __init__(self, r, charla):
        self.r = r
        self.devs = casa(r)
        self.turnos = []          # (encendidos_antes, usuario, bot)
        self.ultimo = None        # dispositivo del que se hablo (pronombres)
        self.charla = charla      # generador de turnos de charla

    # ── utilidades ────────────────────────────────────────────────────
    def turno(self, usuario, bot):
        usuario = (" " + usuario + " ").replace(" de el ", " del ").replace(" a el ", " al ").strip()
        self.turnos.append((lista_e(self.devs), ruido(usuario, self.r), bot))

    def de_tipo(self, cond):
        return [d for d in self.devs if cond(d)]

    def ref(self, d, permitir_tipo=True):
        """Como se refiere el usuario a d (sin ambiguedad)."""
        r = self.r
        opciones = [f"{articulo(d.nombre)} {con_tildes(d.nombre.lower())}"]
        mismos = [x for x in self.devs if x.palabra == d.palabra]
        n_luces = len(self.de_tipo(lambda x: x.tipo in LUCES))
        if permitir_tipo and len(mismos) == 1 and (d.palabra != "luz" or n_luces == 1):
            p = con_tildes(d.palabra)
            opciones += [f"{articulo(p)} {p}"] * 2
            if d.tipo in LUCES and n_luces == 1:
                opciones.append("la luz")
        if d.sala and len([x for x in self.devs if x.sala == d.sala]) == 1:
            p = con_tildes(d.palabra)
            opciones.append(f"{articulo(p)} {p} de{'l' if articulo(d.sala) == 'el' else ' la'} {con_tildes(d.sala)}")
        return r.choice(opciones)

    def orden(self, *clausulas):
        return "<c> " + " y ".join(clausulas)

    def aplicar(self, d, on):
        d.on = on
        self.ultimo = d

    # ── ordenes directas ─────────────────────────────────────────────
    def encender(self, d=None):
        r = self.r
        d = d or r.choice(self.devs)
        if d.tipo == "cortina":
            return self.abrir(d)
        v = r.choice(["enciende", "prende", "activa", "conecta", "enciéndeme", "dale a", "quiero encender",
                      "puedes encender", "arranca" if d.tipo == "motor" else "ilumina" if d.tipo in LUCES else "activa"])
        u = f"{v} {self.ref(d)}"
        if r.random() < 0.1:
            u = f"pon {self.ref(d)} {'encendida' if articulo(d.nombre) == 'la' else 'encendido'}"
        self.turno(u, self.orden(f"enciende {d.nombre}"))
        self.aplicar(d, True)

    def apagar(self, d=None):
        r = self.r
        d = d or r.choice(self.devs)
        if d.tipo == "cortina":
            return self.cerrar(d)
        v = r.choice(["apaga", "apágame", "desactiva", "desconecta", "quita", "corta", "para" if d.tipo == "motor" else "apaga",
                      "puedes apagar", "quiero apagar", "mata"])
        self.turno(f"{v} {self.ref(d)}", self.orden(f"{'para' if v == 'para' else 'apaga'} {d.nombre}"))
        self.aplicar(d, False)

    def nivel(self, d=None):
        r = self.r
        cands = self.de_tipo(lambda x: x.tipo in BRILLO_OK or x.tipo in ("motor", "cortina"))
        if not cands:
            return self.encender()
        d = d or r.choice(cands)
        n = r.choice([10, 20, 25, 30, 40, 50, 60, 70, 75, 80, 90, 100])
        dicho = numero_dicho(n, r)
        que = {"motor": "la velocidad de", "cortina": ""}.get(d.tipo, r.choice(["el brillo de", "", ""]))
        u = r.choice([f"pon {self.ref(d)} al {dicho}", f"pon {que} {self.ref(d)} al {dicho}".replace("  ", " "),
                      f"ajusta {self.ref(d)} al {dicho}", f"deja {self.ref(d)} al {dicho}",
                      f"{self.ref(d)} al {dicho}", f"cambia {self.ref(d)} al {dicho}"])
        if n == 50 and r.random() < 0.3:
            u = f"pon {self.ref(d)} a la mitad"
        if n == 100 and r.random() < 0.3:
            u = f"pon {self.ref(d)} al máximo"
        if d.tipo == "cortina":
            self.turno(u, self.orden(f"abre {d.nombre} al {n}"))
        else:
            self.turno(u, self.orden(f"pon {d.nombre} al {n}"))
        self.aplicar(d, True)

    def subir_bajar(self, d=None):
        r = self.r
        cands = self.de_tipo(lambda x: x.tipo in BRILLO_OK or x.tipo == "motor")
        if not cands:
            return self.encender()
        d = d or r.choice(cands)
        sube = r.random() < 0.5
        poco = r.random() < 0.35
        if d.tipo == "motor":
            u = r.choice([f"{'sube' if sube else 'baja'} {self.ref(d)}",
                          f"{'más rápido' if sube else 'más despacio'} {self.ref(d)}",
                          f"pon {self.ref(d)} {'más rápido' if sube else 'más lento'}"])
        else:
            u = r.choice([f"{'sube' if sube else 'baja'} {self.ref(d)}", f"{'más' if sube else 'menos'} brillo en {self.ref(d)}",
                          f"{'aumenta' if sube else 'reduce'} el brillo de {self.ref(d)}"])
        if poco:
            u += r.choice([" un poco", " un poquito"])
        self.turno(u, self.orden(f"{'sube' if sube else 'baja'} {d.nombre}" + (" un poco" if poco else "")))
        self.ultimo = d

    def color(self, d=None):
        r = self.r
        cands = self.de_tipo(lambda x: x.tipo in COLOR_OK)
        if not cands:
            return self.encender()
        d = d or r.choice(cands)
        c = r.choice(COLORES)
        dicho = r.choice(COLOR_DICHO.get(c, [c]))
        n = r.choice([None, None, None, 30, 50, 70, 100])
        extra = f" al {numero_dicho(n, r)}" if n else ""
        u = r.choice([f"pon {self.ref(d)} en {dicho}{extra}", f"pon {self.ref(d)} de color {dicho}{extra}",
                      f"cambia {self.ref(d)} a {dicho}{extra}", f"quiero {self.ref(d)} en {dicho}",
                      f"{self.ref(d)} en {dicho}{extra}", f"colorea {self.ref(d)} de {dicho}"])
        if "quiero" in u or "colorea" in u:
            n = None
        self.turno(u, self.orden(f"pon {d.nombre} {c}" + (f" al {n}" if n else "")))
        self.aplicar(d, True)

    def abrir(self, d=None):
        r = self.r
        cands = self.de_tipo(lambda x: x.tipo == "cortina")
        if not cands:
            return self.encender()
        d = d or r.choice(cands)
        poco = r.random() < 0.25
        u = r.choice([f"abre {self.ref(d)}", f"sube {self.ref(d)}", f"levanta {self.ref(d)}", f"ábreme {self.ref(d)}"])
        if poco:
            self.turno(u + " un poco", self.orden(f"abre {d.nombre} al 30"))
        else:
            self.turno(u, self.orden(f"abre {d.nombre}"))
        self.aplicar(d, True)

    def cerrar(self, d=None):
        r = self.r
        cands = self.de_tipo(lambda x: x.tipo == "cortina")
        if not cands:
            return self.apagar()
        d = d or r.choice(cands)
        u = r.choice([f"cierra {self.ref(d)}", f"baja {self.ref(d)}", f"ciérrame {self.ref(d)}", f"cierra del todo {self.ref(d)}"])
        self.turno(u, self.orden(f"cierra {d.nombre}"))
        self.aplicar(d, False)

    def parar_invertir(self):
        r = self.r
        cands = self.de_tipo(lambda x: x.tipo in ("motor", "cortina"))
        if not cands:
            return self.apagar()
        d = r.choice(cands)
        if d.tipo == "motor" and r.random() < 0.4:
            self.turno(r.choice([f"invierte {self.ref(d)}", f"cambia el sentido de {self.ref(d)}",
                                 f"pon {self.ref(d)} al revés", f"gira {self.ref(d)} al otro lado"]),
                       self.orden(f"invierte {d.nombre}"))
        else:
            self.turno(r.choice([f"para {self.ref(d)}", f"detén {self.ref(d)}", f"frena {self.ref(d)}", "para", "stop"])
                       if len(cands) == 1 else f"para {self.ref(d)}", self.orden(f"para {d.nombre}"))
        self.ultimo = d

    def varias(self):
        """Dos ordenes en una frase."""
        r = self.r
        if len(self.devs) < 2:
            return self.encender()
        a, b = r.sample(self.devs, 2)
        va, vb = r.random() < 0.5, r.random() < 0.5
        def parte(d, on):
            if d.tipo == "cortina":
                return ("abre" if on else "cierra"), ("abre" if on else "cierra")
            return (r.choice(["enciende", "prende"]) if on else r.choice(["apaga", "desactiva"])), ("enciende" if on else "apaga")
        ua, ca = parte(a, va)
        ub, cb = parte(b, vb)
        une = r.choice([" y ", ", ", " y también ", " y luego "])
        if ca == cb and r.random() < 0.4:
            u = f"{ua} {self.ref(a)} y {self.ref(b)}"
        else:
            u = f"{ua} {self.ref(a)}{une}{ub} {self.ref(b)}"
        self.turno(u, self.orden(f"{ca} {a.nombre}", f"{cb} {b.nombre}"))
        a.on, b.on = va, vb
        self.ultimo = b

    def grupo(self):
        r = self.r
        on = r.random() < 0.4
        luces = self.de_tipo(lambda x: x.tipo in LUCES)
        x = r.random()
        if x < 0.45 or not luces:
            u = r.choice(["apaga todo", "apágalo todo", "apaga todos los dispositivos", "desconecta todo"] if not on else
                         ["enciende todo", "prende todo", "enciéndelo todo", "activa todo"])
            self.turno(u, self.orden(("enciende" if on else "apaga") + " todo"))
            for d in self.devs:
                d.on = on
        else:
            u = r.choice(["apaga las luces", "apaga todas las luces", "quita las luces"] if not on else
                         ["enciende las luces", "prende todas las luces", "enciende todas las luces"])
            self.turno(u, self.orden(("enciende" if on else "apaga") + " las luces"))
            for d in luces:
                d.on = on

    def todo_menos(self):
        r = self.r
        if len(self.devs) < 3:
            return self.grupo()
        excepto = r.choice(self.devs)
        resto = [d for d in self.devs if d is not excepto][:4]
        on = r.random() < 0.3
        verbo = "enciende" if on else "apaga"
        u = f"{verbo} todo menos {self.ref(excepto)}" if r.random() < 0.7 else f"{verbo} todo excepto {self.ref(excepto)}"
        cl = []
        for d in resto:
            if d.tipo == "cortina":
                cl.append(("abre " if on else "cierra ") + d.nombre)
            else:
                cl.append(f"{verbo} {d.nombre}")
            d.on = on
        self.turno(u, self.orden(*cl))

    def lo_encendido(self):
        on = [d for d in self.devs if d.on]
        u = self.r.choice(["apaga lo que esté encendido", "apaga lo que haya encendido", "apaga lo que esté prendido"])
        if not on:
            self.turno(u, "No hay nada encendido.")
            return
        cl = [("cierra " if d.tipo == "cortina" else "apaga ") + d.nombre for d in on[:4]]
        for d in on:
            d.on = False
        self.turno(u, self.orden(*cl))

    # ── frases indirectas ────────────────────────────────────────────
    def indirecta(self):
        r = self.r
        luces = self.de_tipo(lambda x: x.tipo in LUCES)
        vent = [d for d in self.devs if d.palabra in ("ventilador", "abanico", "extractor")]
        cort = self.de_tipo(lambda x: x.tipo == "cortina")
        calef = [d for d in self.devs if d.palabra == "calefactor"]
        rgb = self.de_tipo(lambda x: x.tipo in COLOR_OK)
        caso = r.choice(["oscuro", "oscuro", "calor", "calor", "frio", "dormir", "salir", "leer", "cine", "relax",
                         "luz_mucha", "llegar"])
        if caso == "oscuro":
            sala = r.choice([None, None] + [d.sala for d in luces if d.sala])
            u = r.choice(["está muy oscuro", "no veo nada", "qué oscuro está esto", "aquí no se ve nada",
                          "necesito luz", "falta luz"])
            enla = [d for d in luces if d.sala == sala] if sala else []
            if sala:
                u += f" en {articulo(sala)} {con_tildes(sala)}"
            if not luces:
                self.turno(u, "No tienes ninguna luz configurada." if not cort else "No hay luces, pero puedo abrir la cortina.")
                return
            objetivo = enla if enla else (luces if len(luces) == 1 else None)
            if objetivo:
                d = objetivo[0]
                self.turno(u, self.orden(f"enciende {d.nombre}"))
                self.aplicar(d, True)
            else:
                self.turno(u, self.orden("enciende las luces"))
                for d in luces:
                    d.on = True
        elif caso == "calor":
            u = r.choice(["tengo calor", "hace mucho calor", "me muero de calor", "qué calor hace", "estoy sudando",
                          "hace bochorno"])
            if vent:
                d = vent[0]
                if d.on:
                    self.turno(u, self.orden(f"sube {d.nombre}"))
                else:
                    self.turno(u, self.orden(f"enciende {d.nombre}"))
                self.aplicar(d, True)
            elif calef and calef[0].on:
                self.turno(u, self.orden(f"apaga {calef[0].nombre}"))
                self.aplicar(calef[0], False)
            else:
                self.turno(u, r.choice(["No tienes ningún ventilador configurado.",
                                        "Lo siento, no hay ventilador en la lista de dispositivos."]))
        elif caso == "frio":
            u = r.choice(["tengo frío", "hace frío", "qué frío", "me estoy congelando", "hace mucho frío"])
            if vent and vent[0].on:
                self.turno(u, self.orden(f"apaga {vent[0].nombre}"))
                self.aplicar(vent[0], False)
            elif calef:
                self.turno(u, self.orden(f"enciende {calef[0].nombre}"))
                self.aplicar(calef[0], True)
            elif cort:
                self.turno(u, self.orden(f"cierra {cort[0].nombre}"))
                self.aplicar(cort[0], False)
            else:
                self.turno(u, "No tengo calefactor. ¡Abrígate bien!")
        elif caso in ("dormir", "salir"):
            u = r.choice(["me voy a dormir", "hora de dormir", "me acuesto ya", "me voy a la cama", "a dormir"]
                         if caso == "dormir" else ["me voy", "salgo de casa", "me voy a trabajar", "me voy de casa",
                                                   "nos vamos"])
            self.turno(u, self.orden("apaga todo"))
            for d in self.devs:
                d.on = False
        elif caso == "llegar":
            u = r.choice(["ya llegué", "estoy en casa", "ya estoy aquí", "hola, ya volví"])
            ent = [d for d in luces if d.sala in ("entrada", "pasillo", "sala", "salon")]
            d = (ent or luces or [None])[0]
            if d:
                self.turno(u, self.orden(f"enciende {d.nombre}"))
                self.aplicar(d, True)
            else:
                self.turno(u, "¡Bienvenido a casa!")
        elif caso == "leer":
            u = r.choice(["quiero leer", "voy a leer un rato", "necesito luz para leer", "voy a estudiar"])
            if luces:
                d = r.choice(luces)
                self.turno(u, self.orden(f"enciende {d.nombre}", f"pon {d.nombre} al 100"))
                self.aplicar(d, True)
            else:
                self.turno(u, "No tienes luces configuradas.")
        elif caso == "cine":
            u = r.choice(["vamos a ver una película", "modo cine", "voy a ver la tele", "pon ambiente de cine"])
            cl = []
            for d in rgb[:1]:
                cl.append(f"pon {d.nombre} al 20")
                d.on = True
            for d in [x for x in luces if x not in rgb][:2]:
                cl.append(f"apaga {d.nombre}")
                d.on = False
            for d in cort[:1]:
                cl.append(f"cierra {d.nombre}")
                d.on = False
            self.turno(u, self.orden(*cl) if cl else "No tengo nada que ajustar para el cine.")
        elif caso == "relax":
            u = r.choice(["pon un ambiente relajado", "quiero relajarme", "algo romántico", "ambiente tranquilo"])
            if rgb:
                d = rgb[0]
                c = r.choice(["morado", "rojo", "azul", "lila", "ambar", "rosa"])
                self.turno(u, self.orden(f"pon {d.nombre} {c} al 30"))
                self.aplicar(d, True)
            elif luces:
                d = luces[0]
                self.turno(u, self.orden(f"pon {d.nombre} al 30"))
                self.aplicar(d, True)
            else:
                self.turno(u, "No tengo luces para crear ambiente.")
        else:  # luz_mucha
            u = r.choice(["hay demasiada luz", "me molesta la luz", "hay mucha luz", "me deslumbra"])
            on = [d for d in luces if d.on]
            if cort and not on:
                self.turno(u, self.orden(f"cierra {cort[0].nombre}"))
                self.aplicar(cort[0], False)
            elif on:
                self.turno(u, self.orden(f"baja {on[0].nombre}"))
                self.ultimo = on[0]
            else:
                self.turno(u, "Ahora mismo no hay ninguna luz encendida.")

    # ── referencias al turno anterior ────────────────────────────────
    def pronombre(self):
        r = self.r
        d = self.ultimo
        if d is None:
            return self.encender()
        f = articulo(d.nombre) == "la"
        lo = "la" if f else "lo"
        opciones = [(f"apága{lo}", f"apaga {d.nombre}", False), (f"enciénde{lo}", f"enciende {d.nombre}", True),
                    (f"ahora apága{lo}", f"apaga {d.nombre}", False), ("y ahora apágalo otra vez", f"apaga {d.nombre}", False)]
        if d.tipo in BRILLO_OK or d.tipo == "motor":
            n = r.choice([20, 30, 50, 70, 100])
            opciones += [(f"pon{lo} al {numero_dicho(n, r)}", f"pon {d.nombre} al {n}", True),
                         (f"sube{lo} un poco", f"sube {d.nombre} un poco", True),
                         (f"bája{lo}", f"baja {d.nombre}", True), ("un poco más", f"sube {d.nombre} un poco", True),
                         ("un poco menos", f"baja {d.nombre} un poco", True)]
        if d.tipo in COLOR_OK:
            c = r.choice(COLORES)
            opciones += [(f"ahora pon{lo} en {r.choice(COLOR_DICHO.get(c, [c]))}", f"pon {d.nombre} {c}", True),
                         (f"y en {r.choice(COLOR_DICHO.get(c, [c]))}", f"pon {d.nombre} {c}", True)]
        if d.tipo == "cortina":
            opciones = [(f"ciérra{lo}", f"cierra {d.nombre}", False), (f"ábre{lo} del todo", f"abre {d.nombre}", True),
                        (f"déja{lo} a la mitad", f"abre {d.nombre} al 50", True)]
        u, c, on = r.choice(opciones)
        if d.tipo == "cortina" and on is None:
            on = True
        self.turno(u, self.orden(c))
        d.on = on

    def ambigua(self):
        """'Enciende la luz' con dos luces: pregunta y luego ejecuta."""
        r = self.r
        luces = self.de_tipo(lambda x: x.tipo in LUCES)
        if len(luces) < 2:
            return self.encender()
        on = r.random() < 0.6
        verbo = "enciende" if on else "apaga"
        nombres = ", ".join(d.nombre for d in luces[:-1]) + " o " + luces[-1].nombre
        self.turno(r.choice([f"{verbo} la luz", f"{verbo} la lámpara", f"{'prende' if on else 'quita'} la luz"]),
                   f"¿Cuál? Tengo {nombres}.")
        d = r.choice(luces)
        respuesta = r.choice([con_tildes(d.nombre.lower()), f"{articulo(d.nombre)} {con_tildes(d.nombre.lower())}"])
        if d.sala and r.random() < 0.5:
            respuesta = f"la de{'l' if articulo(d.sala) == 'el' else ' la'} {con_tildes(d.sala)}"
        if r.random() < 0.15:
            self.turno(r.choice(["todas", "las dos", "todas las luces"]), self.orden(f"{verbo} las luces"))
            for x in luces:
                x.on = on
            return
        self.turno(respuesta, self.orden(f"{verbo} {d.nombre}"))
        self.aplicar(d, on)

    def no_existe(self):
        r = self.r
        cosas = ["la tele", "la televisión", "el aire acondicionado", "la nevera", "la lavadora", "el horno",
                 "la alarma", "el router", "la puerta", "el microondas", "la calefacción", "el aspirador"]
        cosa = r.choice(cosas)
        u = r.choice([f"enciende {cosa}", f"apaga {cosa}", f"prende {cosa}", f"abre {cosa}"])
        self.turno(u, r.choice([f"No tengo ningún dispositivo que sea {cosa}.",
                                f"No encuentro {cosa} entre tus dispositivos.",
                                f"Lo siento, {cosa} no está en la lista de dispositivos."]))

    def estado(self):
        r = self.r
        if r.random() < 0.4:
            on = [d.nombre for d in self.devs if d.on]
            u = r.choice(["qué está encendido", "qué hay encendido", "qué dispositivos están encendidos",
                          "hay algo encendido"])
            if not on:
                b = "No hay nada encendido."
            elif len(on) == 1:
                b = f"Solo está encendido {on[0]}."
            else:
                b = "Están encendidos: " + ", ".join(on[:-1]) + " y " + on[-1] + "."
            self.turno(u, b)
            return
        if r.random() < 0.3:
            u = r.choice(["qué dispositivos tengo", "qué puedes controlar", "lista de dispositivos", "qué aparatos hay"])
            ns = [d.nombre for d in self.devs]
            b = ("Tienes " + ns[0] + ".") if len(ns) == 1 else ("Tienes: " + ", ".join(ns[:-1]) + " y " + ns[-1] + ".")
            self.turno(u, b)
            return
        d = r.choice(self.devs)
        e = "encendida" if articulo(d.nombre) == "la" else "encendido"
        if d.tipo == "cortina":
            e = "abierta" if articulo(d.nombre) == "la" else "abierto"
        u = r.choice([f"está {e} {self.ref(d)}", f"{self.ref(d)} está {e}", f"cómo está {self.ref(d)}"])
        if d.on:
            b = f"Sí, {d.nombre} está {e}."
        else:
            b = f"No, {d.nombre} está {'cerrada' if e == 'abierta' else 'cerrado' if e == 'abierto' else 'apagada' if e == 'encendida' else 'apagado'}."
        self.turno(u, b)
        self.ultimo = d

    def negacion(self):
        d = self.r.choice(self.devs)
        u = self.r.choice([f"no apagues {self.ref(d)}", f"deja {self.ref(d)} como está", f"no toques {self.ref(d)}",
                           "nada, olvídalo", "no hagas nada", "cancela"])
        self.turno(u, self.r.choice(["Vale, no hago nada.", "De acuerdo, lo dejo como está.", "Entendido."]))

    def charlar(self):
        for u, b in self.charla(self.r):
            self.turnos.append((lista_e(self.devs), u, b))


ACCIONES = [("encender", 14), ("apagar", 12), ("nivel", 9), ("subir_bajar", 5), ("color", 7), ("abrir", 3),
            ("cerrar", 3), ("parar_invertir", 3), ("varias", 7), ("grupo", 5), ("todo_menos", 3),
            ("lo_encendido", 2), ("indirecta", 12), ("pronombre", 8), ("ambigua", 4), ("no_existe", 3),
            ("estado", 5), ("negacion", 2), ("charlar", 10)]


def escena(r, charla):
    e = Escena(r, charla)
    metodos, pesos = zip(*ACCIONES)
    for _ in range(r.choice([1, 1, 2, 2, 3, 3, 4, 5])):
        getattr(e, r.choices(metodos, pesos)[0])()
    return lista_d(e.devs), e.turnos


if __name__ == "__main__":
    r = random.Random(3)
    charla_demo = lambda rr: [("hola", "¡Hola! ¿En qué te ayudo?")]
    for _ in range(6):
        d, turnos = escena(r, charla_demo)
        print("<d>", d)
        for e, u, b in turnos:
            print("  <e>", e)
            print("  <u>", u)
            print("  <b>", b)
        print("---")
