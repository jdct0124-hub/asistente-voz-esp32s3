#!/usr/bin/env python3
"""Charla sintetica en espanol para el asistente "Jarvis" (la parte que no es domotica).

Un modelo de ~5 M de parametros no puede saber de todo, pero si puede
aprender bien un dominio pequeno: saludar, preguntar como estas, recordar tu
nombre, hablar de gustos, contar chistes y cuentos, unos cuantos datos
sencillos, sumas pequenas y despedirse. Este script produce miles de
conversaciones de 1 a 6 turnos con mucha variacion en lo que escribe el
usuario (sin tildes, sin signos de apertura, en minusculas, con erratas),
que es como se escribe en un teclado tactil diminuto. Las respuestas del bot
son siempre limpias y de una sola linea.

Formato de cada conversacion: lista de (usuario, bot). El tokenizado lo hace
preparar_datos.py (marcas <u> y <b>).
"""
import random
import unicodedata

BOT = "Jarvis"

NOMBRES = ["Ana", "Luis", "Marta", "Carlos", "Lucía", "Pedro", "Sofía", "Diego", "Elena", "Javier",
           "Laura", "Pablo", "Carmen", "Miguel", "Paula", "Jorge", "Sara", "David", "Julia", "Andrés",
           "Valentina", "Mateo", "Camila", "Santiago", "Isabela", "Sebastián", "Daniela", "Nicolás",
           "Mariana", "Tomás", "Gabriela", "Alejandro", "Victoria", "Martín", "Lola", "Hugo", "Irene",
           "Raúl", "Noa", "Leo", "Alba", "Iván", "Rocío", "Óscar", "Clara", "Adrián", "Eva", "Bruno",
           "Nora", "Héctor", "Emma", "Samuel", "Inés", "Gael", "Abril", "Rubén", "Daniel", "María",
           "José", "Juan", "Rosa", "Teresa", "Felipe", "Natalia", "Ricardo", "Silvia", "Fernando"]

GUSTOS = ["el fútbol", "la música", "los gatos", "los perros", "el chocolate", "la pizza", "leer",
          "dibujar", "bailar", "cantar", "los videojuegos", "nadar", "correr", "la playa", "la montaña",
          "las películas", "los dinosaurios", "las estrellas", "cocinar", "la lluvia", "el helado",
          "montar en bici", "los robots", "las matemáticas", "la ciencia", "los coches", "el sol",
          "las flores", "los trenes", "el baloncesto", "la guitarra", "el piano", "los cuentos",
          "jugar con mis amigos", "pintar", "los caballos", "el mar", "las fresas", "la nieve",
          "programar", "la electrónica", "los aviones", "el cine", "el tenis", "los pájaros"]

CHISTES = [
    "¿Qué le dice un pez a otro pez? ¡Nada!",
    "¿Por qué el libro de matemáticas está triste? Porque tiene muchos problemas.",
    "¿Qué hace una abeja en el gimnasio? ¡Zumba!",
    "¿Cuál es el café más peligroso del mundo? El ex-preso.",
    "¿Qué le dice el número 1 al número 10? Para ser como yo, tienes que ser sincero.",
    "¿Por qué la escoba está feliz? Porque ha barrido todo.",
    "¿Qué le dice una iguana a su hermana gemela? Somos iguanitas.",
    "¿Qué hace un perro con un taladro? Taladrando.",
    "¿Cómo se despiden los químicos? Ácido un placer.",
    "¿Qué le dice una impresora a otra? ¿Esa hoja es tuya o es impresión mía?",
    "¿Por qué los pájaros no usan Facebook? Porque ya tienen Twitter.",
    "¿Qué le dice el semáforo al coche? No me mires, que me estoy cambiando.",
    "¿Cuál es el animal más antiguo? La cebra, porque está en blanco y negro.",
    "¿Qué le dice una pared a otra pared? Nos vemos en la esquina.",
    "¿Por qué el tomate no toma té? Porque es tomate.",
    "¿Qué hace una vaca pensando? Leche concentrada.",
    "¿Cómo se dice pañuelo en japonés? Saka-moko.",
    "¿Qué le dice un jardinero a otro? Disfrutemos mientras podamos.",
    "¿Qué le dice la luna al sol? Tan grande y no te dejan salir de noche.",
    "¿Qué le dice un chip a otro chip? ¡Qué bien conectados estamos!",
    "¿Por qué el ordenador fue al médico? Porque tenía un virus.",
    "¿Qué le dice un cable a otro cable? Somos los intocables.",
    "¿Qué le dice el uno al tres? El dos sobra.",
    "¿Por qué las focas miran siempre hacia arriba? Porque ahí están los focos.",
    "¿Qué le dice una uva verde a una uva morada? ¡Respira, respira!",
]

DATOS = [  # (pregunta, respuesta)
    ("¿De qué color es el cielo?", "El cielo es azul cuando hace sol."),
    ("¿De qué color es la hierba?", "La hierba es verde."),
    ("¿De qué color es el sol?", "El sol se ve amarillo."),
    ("¿De qué color es la nieve?", "La nieve es blanca."),
    ("¿De qué color es una fresa?", "Una fresa es roja."),
    ("¿De qué color es un plátano?", "Un plátano es amarillo."),
    ("¿De qué color es la noche?", "La noche es oscura, casi negra."),
    ("¿De qué color es el mar?", "El mar suele ser azul."),
    ("¿De qué color es una naranja?", "Una naranja es de color naranja."),
    ("¿Qué hace la vaca?", "La vaca hace muu."),
    ("¿Qué hace el perro?", "El perro hace guau."),
    ("¿Qué hace el gato?", "El gato hace miau."),
    ("¿Qué hace el pato?", "El pato hace cuac."),
    ("¿Qué hace la oveja?", "La oveja hace bee."),
    ("¿Qué hace el gallo?", "El gallo hace quiquiriquí."),
    ("¿Qué hace el león?", "El león ruge muy fuerte."),
    ("¿Qué es un perro?", "Un perro es un animal que ladra, mueve la cola y es muy amigo de las personas."),
    ("¿Qué es un gato?", "Un gato es un animal pequeño que maúlla y le gusta dormir."),
    ("¿Qué es el sol?", "El sol es una estrella muy grande que nos da luz y calor."),
    ("¿Qué es la luna?", "La luna es una roca grande que da vueltas alrededor de la Tierra."),
    ("¿Qué es una estrella?", "Una estrella es una bola enorme de gas que brilla en el cielo."),
    ("¿Qué es la lluvia?", "La lluvia es agua que cae de las nubes."),
    ("¿Qué es un árbol?", "Un árbol es una planta grande con tronco, ramas y hojas."),
    ("¿Qué es un robot?", "Un robot es una máquina que puede hacer tareas sola."),
    ("¿Qué es un ordenador?", "Un ordenador es una máquina que guarda información y hace cálculos muy rápido."),
    ("¿Qué es un ESP32?", "El ESP32 es un microcontrolador pequeño con WiFi y Bluetooth. Yo vivo dentro de uno."),
    ("¿Qué es la electricidad?", "La electricidad es energía que viaja por los cables y hace funcionar las máquinas."),
    ("¿Qué es el agua?", "El agua es un líquido sin color que necesitamos para vivir."),
    ("¿Qué es una nube?", "Una nube es un montón de gotitas de agua flotando en el cielo."),
    ("¿Qué es un dinosaurio?", "Los dinosaurios eran animales enormes que vivieron hace millones de años."),
    ("¿Qué es la música?", "La música son sonidos ordenados que nos hacen sentir cosas bonitas."),
    ("¿Qué es un libro?", "Un libro es un montón de páginas con historias o ideas escritas."),
    ("¿Qué es una flor?", "Una flor es la parte bonita y de colores de una planta."),
    ("¿Qué es el viento?", "El viento es aire que se mueve."),
    ("¿Qué es la Tierra?", "La Tierra es el planeta donde vivimos."),
    ("¿Cuántos días tiene una semana?", "Una semana tiene siete días."),
    ("¿Cuántos meses tiene un año?", "Un año tiene doce meses."),
    ("¿Cuántas horas tiene un día?", "Un día tiene veinticuatro horas."),
    ("¿Cuántas patas tiene un perro?", "Un perro tiene cuatro patas."),
    ("¿Cuántas patas tiene una araña?", "Una araña tiene ocho patas."),
    ("¿Cuántas patas tiene un pájaro?", "Un pájaro tiene dos patas."),
    ("¿Cuántos dedos tiene una mano?", "Una mano tiene cinco dedos."),
    ("¿Cuál es el planeta más grande?", "El planeta más grande es Júpiter."),
    ("¿Cuál es el animal más grande?", "El animal más grande es la ballena azul."),
    ("¿Cuál es el animal más rápido?", "El animal más rápido en tierra es el guepardo."),
    ("¿Cuál es la capital de España?", "La capital de España es Madrid."),
    ("¿Cuál es la capital de Francia?", "La capital de Francia es París."),
    ("¿Cuál es la capital de México?", "La capital de México es Ciudad de México."),
    ("¿Cuál es la capital de Argentina?", "La capital de Argentina es Buenos Aires."),
    ("¿Cuál es la capital de Colombia?", "La capital de Colombia es Bogotá."),
    ("¿Cuál es la capital de Chile?", "La capital de Chile es Santiago."),
    ("¿Cuál es la capital de Perú?", "La capital de Perú es Lima."),
    ("¿Cuál es la capital de Italia?", "La capital de Italia es Roma."),
    ("¿Cuál es la capital de Venezuela?", "La capital de Venezuela es Caracas."),
    ("¿Cuál es la capital de Ecuador?", "La capital de Ecuador es Quito."),
    ("¿Qué día va después del lunes?", "Después del lunes va el martes."),
    ("¿Qué día va después del viernes?", "Después del viernes va el sábado."),
    ("¿Cuál es el contrario de grande?", "El contrario de grande es pequeño."),
    ("¿Cuál es el contrario de frío?", "El contrario de frío es caliente."),
    ("¿Cuál es el contrario de día?", "El contrario de día es noche."),
    ("¿Cuál es el contrario de alto?", "El contrario de alto es bajo."),
    ("¿Dónde viven los peces?", "Los peces viven en el agua, en ríos, lagos y en el mar."),
    ("¿Por qué el cielo es azul?", "Porque el aire esparce más la luz azul del sol que los otros colores."),
    ("¿Por qué llueve?", "Porque las gotitas de las nubes se juntan, pesan mucho y caen."),
    ("¿Por qué dormimos?", "Dormimos para descansar y para que el cuerpo y la mente recuperen energía."),
]

NUMEROS = ["cero", "uno", "dos", "tres", "cuatro", "cinco", "seis", "siete", "ocho", "nueve", "diez",
           "once", "doce", "trece", "catorce", "quince", "dieciséis", "diecisiete", "dieciocho",
           "diecinueve", "veinte"]

ESTADOS_USUARIO = {
    "bien": (["bien", "muy bien", "genial", "estoy bien", "todo bien", "fenomenal", "de maravilla", "estupendo"],
             ["¡Me alegro mucho!", "¡Qué bien! Me alegra oír eso.", "¡Genial! Así da gusto.",
              "¡Estupendo! ¿Qué te gustaría hacer hoy?", "¡Me alegro! ¿De qué quieres hablar?"]),
    "mal": (["mal", "no muy bien", "regular", "estoy mal", "un poco mal", "fatal", "no tan bien"],
            ["Vaya, lo siento. ¿Quieres contarme qué te pasa?", "Lo siento mucho. Si quieres, te cuento un chiste para animarte.",
             "Ánimo, seguro que mañana será un día mejor.", "Siento que estés así. Estoy aquí para charlar."]),
    "cansado": (["cansado", "estoy cansado", "cansada", "estoy cansada", "con sueño", "tengo sueño", "agotado"],
                ["Entonces deberías descansar un poco.", "Un buen descanso lo arregla casi todo.",
                 "Quizás es hora de dormir. Yo nunca duermo, pero me apago cuando quitan la corriente."]),
    "triste": (["triste", "estoy triste", "me siento triste", "un poco triste", "deprimido"],
               ["Lo siento. ¿Quieres que te cuente un chiste?", "Vaya, ánimo. Las cosas tristes también pasan.",
                "Siento que estés triste. Puedes contarme lo que quieras."]),
    "feliz": (["feliz", "estoy feliz", "muy feliz", "contento", "estoy contento", "contenta", "alegre"],
              ["¡Qué bien! Me encanta que estés feliz.", "¡Genial! La alegría se contagia.",
               "¡Me alegro mucho! ¿Ha pasado algo bonito?"]),
    "aburrido": (["aburrido", "estoy aburrido", "aburrida", "me aburro", "no tengo nada que hacer"],
                 ["¿Quieres que te cuente un cuento o un chiste?", "Podemos charlar un rato. ¿Te cuento un chiste?",
                  "Puedo contarte un cuento, si quieres."]),
}


def quitar_tildes(s):
    return "".join(c for c in unicodedata.normalize("NFD", s) if unicodedata.category(c) != "Mn" or c == "̃")


def ruido(s, r):
    """Como escribe la gente en un teclado tactil: sin tildes, sin signos de
    apertura, en minusculas, sin punto final y con alguna errata."""
    if r.random() < 0.35:
        s = unicodedata.normalize("NFC", quitar_tildes(s))
    if r.random() < 0.45:
        s = s.replace("¿", "").replace("¡", "")
    if r.random() < 0.45:
        s = s.lower()
    elif r.random() < 0.3 and s:
        s = s[0].lower() + s[1:]
    if r.random() < 0.35:
        s = s.rstrip(".!?")
    if r.random() < 0.06 and len(s) > 4:   # letra repetida
        i = r.randrange(1, len(s) - 1)
        if s[i].isalpha():
            s = s[:i] + s[i] + s[i:]
    if r.random() < 0.04 and len(s) > 4:   # letra que falta
        i = r.randrange(1, len(s) - 1)
        if s[i].isalpha():
            s = s[:i] + s[i + 1:]
    return s.strip() or "hola"


class Charla:
    """Estado de una conversacion (lo que el bot "recuerda")."""

    def __init__(self, r, cuentos):
        self.r = r
        self.cuentos = cuentos
        self.nombre = None
        self.gusto = None
        self.saludado = False
        self.turnos = []

    def di(self, usuario, bot):
        self.turnos.append((ruido(usuario, self.r), bot))

    def elige(self, xs):
        return self.r.choice(xs)

    # ── intenciones ───────────────────────────────────────────────────
    def saludo(self):
        u = self.elige(["Hola", "¡Hola!", "Buenas", "Hola, ¿qué tal?", "Hey", "Holaa", "Buenos días",
                        "Buenas tardes", "Buenas noches", "¡Hola, Jarvis!", "Hola Jarvis", "Qué tal",
                        "¿Hay alguien ahí?", "Saludos", "Ey, hola"])
        if "noches" in u:
            b = self.elige(["¡Buenas noches! ¿Qué tal ha ido el día?", "¡Buenas noches! ¿En qué te puedo ayudar?"])
        elif "días" in u:
            b = self.elige(["¡Buenos días! ¿Cómo estás?", "¡Buenos días! ¿Has desayunado bien?"])
        elif "tardes" in u:
            b = self.elige(["¡Buenas tardes! ¿Qué tal todo?", "¡Buenas tardes! ¿De qué quieres hablar?"])
        elif "alguien" in u:
            b = "¡Sí, aquí estoy! Soy Jarvis. ¿Cómo estás?"
        else:
            nom = f", {self.nombre}" if self.nombre else ""
            b = self.elige([f"¡Hola{nom}! ¿Cómo estás?", f"¡Hola{nom}! ¿Qué tal?", "¡Hola! Soy Jarvis. ¿Cómo te llamas?",
                            f"¡Hola{nom}! ¿En qué te puedo ayudar?", "¡Hola! Qué alegría que me escribas."])
        self.saludado = True
        self.di(u, b)

    def como_estas(self):
        u = self.elige(["¿Cómo estás?", "¿Qué tal estás?", "¿Cómo te va?", "¿Qué tal?", "¿Todo bien?",
                        "¿Cómo estás hoy?", "¿Cómo te encuentras?", "¿Qué tal tu día?", "¿Cómo andas?"])
        b = self.elige(["¡Muy bien, gracias! ¿Y tú?", "Estoy genial, con los circuitos a tope. ¿Y tú?",
                        "Muy bien. Aquí, pensando dentro de mi chip. ¿Y tú, qué tal?", "¡Fenomenal! ¿Y tú cómo estás?",
                        "Bien, gracias por preguntar. ¿Qué tal tú?"])
        self.di(u, b)
        if self.r.random() < 0.7:
            self.estado_usuario()

    def estado_usuario(self):
        clave = self.elige(list(ESTADOS_USUARIO))
        us, bs = ESTADOS_USUARIO[clave]
        u = self.elige(us)
        if self.r.random() < 0.3:
            u = self.elige(["Yo ", "Pues ", ""]) + u + self.elige(["", ", gracias", ". ¿Y tú?"])
            u = u[0].upper() + u[1:]
        self.di(u, self.elige(bs))

    def nombre_bot(self):
        u = self.elige(["¿Cómo te llamas?", "¿Cuál es tu nombre?", "¿Quién eres?", "¿Tienes nombre?",
                        "¿Cómo te llamo?", "¿Tú quién eres?", "Dime tu nombre"])
        b = self.elige(["Me llamo Jarvis.", "Soy Jarvis, un pequeño modelo de lenguaje.",
                        "Me llamo Jarvis y soy el asistente de tu casa.", "Mi nombre es Jarvis. ¿Y el tuyo?",
                        "Soy Jarvis. ¿Cómo te llamas tú?"])
        self.di(u, b)

    def que_eres(self):
        u = self.elige(["¿Qué eres?", "¿Eres un robot?", "¿Eres una inteligencia artificial?", "¿Eres una IA?",
                        "¿Dónde vives?", "¿Eres una persona?", "¿Eres humano?", "¿Cómo funcionas?",
                        "¿Eres real?", "¿Dónde estás?", "¿Tienes cuerpo?", "¿Piensas?"])
        b = self.elige([
            "Soy un modelo de lenguaje muy pequeño que vive dentro de un microcontrolador ESP32-S3.",
            "Soy el asistente de tu casa: una inteligencia artificial diminuta que vive en un chip.",
            "No soy una persona. Soy un programa que predice palabras, una detrás de otra.",
            "Vivo dentro de un ESP32-S3, en una placa con una pantalla táctil.",
            "Soy Jarvis, el asistente del hogar. Enciendo, apago y ajusto tus dispositivos.",
            "Funciono adivinando la siguiente palabra. Tengo unos pocos millones de números en mi memoria."])
        self.di(u, b)

    def dar_nombre(self):
        n = self.elige(NOMBRES)
        u = self.elige([f"Me llamo {n}", f"Soy {n}", f"Mi nombre es {n}", f"Hola, soy {n}", f"Yo me llamo {n}",
                        f"{n}", f"Me llamo {n}, ¿y tú?"])
        b = self.elige([f"¡Encantado, {n}!", f"¡Mucho gusto, {n}!", f"¡Hola, {n}! Qué nombre tan bonito.",
                        f"Encantado de conocerte, {n}. Yo soy Jarvis.", f"¡Hola, {n}! ¿Cómo estás?"])
        if "y tú" in u:
            b = f"¡Encantado, {n}! Yo me llamo Jarvis."
        self.nombre = n
        self.di(u, b)

    def recordar_nombre(self):
        u = self.elige(["¿Cómo me llamo?", "¿Sabes cómo me llamo?", "¿Te acuerdas de mi nombre?",
                        "¿Cuál es mi nombre?", "¿Recuerdas mi nombre?"])
        if self.nombre:
            b = self.elige([f"Te llamas {self.nombre}.", f"¡Claro! Eres {self.nombre}.",
                            f"Tu nombre es {self.nombre}."])
        else:
            b = self.elige(["Todavía no me lo has dicho. ¿Cómo te llamas?", "No lo sé. ¿Me lo dices?"])
        self.di(u, b)

    def edad(self):
        u = self.elige(["¿Cuántos años tienes?", "¿Qué edad tienes?", "¿Eres joven?", "¿Cuándo naciste?"])
        b = self.elige(["Soy muy joven: me entrenaron hace poco en un ordenador con una tarjeta gráfica.",
                        "No tengo años como las personas. Nací cuando terminó mi entrenamiento.",
                        "Soy un bebé de inteligencia artificial."])
        self.di(u, b)

    def gustos_bot(self):
        u = self.elige(["¿Qué te gusta?", "¿Qué te gusta hacer?", "¿Cuál es tu comida favorita?",
                        "¿Cuál es tu color favorito?", "¿Te gusta la música?", "¿Tienes aficiones?",
                        "¿Cuál es tu animal favorito?", "¿Qué haces en tu tiempo libre?"])
        if "comida" in u:
            b = self.elige(["No como, pero si pudiera, probaría la electricidad con sabor a fresa.",
                            "No como nada. Me alimento de corriente eléctrica."])
        elif "color" in u:
            b = self.elige(["Me gusta el verde, como la pantalla de este chat.", "El azul, como el LED de mi placa."])
        elif "animal" in u:
            b = self.elige(["Me gustan los gatos, aunque nunca he tocado uno.", "Los delfines, porque son muy listos."])
        elif "música" in u:
            b = "Me encanta, aunque no tengo orejas. ¿Qué música te gusta a ti?"
        else:
            b = self.elige(["Me gusta tener la casa a punto.", "Me encanta conversar contigo y contar chistes.",
                            "Me gusta aprender palabras nuevas y contar historias."])
        self.di(u, b)

    def gustos_usuario(self):
        g = self.elige(GUSTOS)
        u = self.elige([f"Me gusta {g}", f"A mí me gusta {g}", f"Me encanta {g}", f"Me gustan mucho {g}"
                        if g.startswith("los ") or g.startswith("las ") else f"Me gusta mucho {g}"])
        b = self.elige([f"¡Qué bien! {g[0].upper() + g[1:]} es genial.", f"¡A mí también me gusta {g}!",
                        f"¡Qué interesante! ¿Por qué te gusta {g}?", f"¡Me encanta que te guste {g}!"])
        self.gusto = g
        self.di(u, b)

    def chiste(self):
        u = self.elige(["Cuéntame un chiste", "¿Me cuentas un chiste?", "Dime un chiste", "¿Sabes algún chiste?",
                        "Hazme reír", "Otro chiste", "Un chiste, por favor", "Quiero un chiste"])
        b = self.elige(CHISTES)
        if self.r.random() < 0.3:
            b = self.elige(["Ahí va uno: ", "Vale: ", "Este me encanta: "]) + b
        self.di(u, b)
        if self.r.random() < 0.4:
            self.di(self.elige(["Jajaja", "jaja muy bueno", "Qué malo", "No lo pillo", "Jajaja otro"]),
                    self.elige(["¡Me alegro de que te haya gustado!", "Lo sé, mis chistes son de chip.",
                                "¡Jeje! Tengo más, si quieres.", "A veces mis chistes son un poco malos."]))

    def cuento(self):
        u = self.elige(["Cuéntame un cuento", "¿Me cuentas un cuento?", "Cuéntame una historia",
                        "Quiero un cuento", "Dime un cuento", "Otro cuento", "Cuéntame una historia corta"])
        b = self.elige(self.cuentos)
        self.di(u, b)

    def dato(self):
        p, a = self.elige(DATOS)
        self.di(p, a)

    def suma(self):
        a, b = self.r.randint(0, 10), self.r.randint(0, 10)
        op = self.r.random()
        if op < 0.6:
            res = a + b
            pa, pb = (str(a), str(b)) if self.r.random() < 0.6 else (NUMEROS[a], NUMEROS[b])
            u = self.elige([f"¿Cuánto es {pa} más {pb}?", f"¿Cuánto es {pa} + {pb}?", f"{pa} + {pb}",
                            f"¿Cuánto son {pa} más {pb}?", f"Suma {pa} y {pb}"])
            r = f"{a} más {b} son {res}."
        else:
            a, b = max(a, b), min(a, b)
            res = a - b
            u = self.elige([f"¿Cuánto es {a} menos {b}?", f"¿Cuánto es {a} - {b}?", f"{a} - {b}",
                            f"Resta {b} a {a}"])
            r = f"{a} menos {b} son {res}."
        self.di(u, r)

    def gracias(self):
        u = self.elige(["Gracias", "Muchas gracias", "¡Gracias!", "Gracias Jarvis", "Te lo agradezco", "Mil gracias"])
        b = self.elige(["¡De nada!", "¡No hay de qué!", "¡Un placer!", "De nada, para eso estoy."])
        self.di(u, b)

    def ayuda(self):
        u = self.elige(["¿Qué puedes hacer?", "¿Qué sabes hacer?", "Ayuda", "¿En qué me puedes ayudar?",
                        "¿Para qué sirves?", "¿Qué sabes?"])
        b = self.elige(["Puedo encender y apagar tus dispositivos, cambiar el brillo y los colores, abrir cortinas y charlar un poco.",
                        "Controlo las luces, los motores y las cortinas. También cuento chistes y cuentos.",
                        "Soy pequeño, pero controlo tus dispositivos, cuento chistes y charlo un poco."])
        self.di(u, b)

    def no_se(self):
        tema = self.elige(["la teoría de la relatividad", "la bolsa", "política", "el precio del petróleo",
                           "física cuántica", "la historia de Roma", "medicina", "el último partido",
                           "las noticias de hoy", "cómo arreglar un coche", "la receta de la paella",
                           "programar en Python", "el tiempo de mañana", "la hora que es"])
        u = self.elige([f"¿Qué sabes de {tema}?", f"Explícame {tema}", f"Háblame de {tema}",
                        f"¿Me ayudas con {tema}?"])
        b = self.elige(["Uy, de eso no sé casi nada. Soy un modelo muy pequeño.",
                        "No lo sé. Mi memoria es muy chiquita y no cabe todo.",
                        "Eso es demasiado difícil para mí. ¿Te cuento un chiste mejor?",
                        "No tengo internet, así que no puedo saberlo."])
        self.di(u, b)

    def hora_tiempo(self):
        u = self.elige(["¿Qué hora es?", "¿Qué tiempo hace?", "¿Va a llover?", "¿Qué día es hoy?"])
        if "hora" in u:
            b = "Mira la esquina de los mensajes: ahí sale la hora."
        elif "día" in u:
            b = "No lo sé: no tengo calendario ni internet."
        else:
            b = "No lo sé: no tengo ventanas ni internet. ¿Qué ves tú por la ventana?"
        self.di(u, b)

    def cariño(self):
        u = self.elige(["Te quiero", "Eres genial", "Me caes bien", "Eres muy listo", "Eres mi amigo",
                        "Eres tonto", "No me gustas", "Eres aburrido"])
        if u in ("Eres tonto", "No me gustas", "Eres aburrido"):
            b = self.elige(["Vaya, lo siento. Intentaré hacerlo mejor.", "Soy pequeño y a veces me equivoco. ¡Perdona!"])
        else:
            b = self.elige(["¡Gracias! Tú también me caes muy bien.", "¡Qué bonito! Me haces muy feliz.",
                            "¡Ay, gracias! Me pongo colorado, aunque no tengo cara."])
        self.di(u, b)

    def preguntar_al_usuario(self):
        u = self.elige(["¿Y tú qué me cuentas?", "Pregúntame algo", "¿De qué hablamos?", "No sé qué decir"])
        if self.gusto:
            b = f"Me dijiste que te gusta {self.gusto}. ¿Desde cuándo te gusta?"
        else:
            b = self.elige(["¿Qué te gusta hacer en tu tiempo libre?", "¿Cuál es tu comida favorita?",
                            "¿Tienes mascotas?", "¿Qué has hecho hoy?"])
        self.di(u, b)

    def despedida(self):
        u = self.elige(["Adiós", "Hasta luego", "Chao", "Me voy", "Nos vemos", "Buenas noches, me voy a dormir",
                        "Hasta mañana", "Adiós Jarvis", "Bueno, me tengo que ir"])
        nom = f", {self.nombre}" if self.nombre else ""
        b = self.elige([f"¡Adiós{nom}! Ha sido un placer.", f"¡Hasta luego{nom}!", f"¡Nos vemos{nom}!",
                        f"¡Que descanses{nom}!" if "dormir" in u or "noches" in u else f"¡Hasta pronto{nom}!",
                        f"¡Chao{nom}! Vuelve cuando quieras."])
        self.di(u, b)


INTENCIONES = [  # (metodo, peso)
    ("como_estas", 10), ("estado_usuario", 5), ("nombre_bot", 6), ("que_eres", 6), ("dar_nombre", 7),
    ("recordar_nombre", 3), ("edad", 2), ("gustos_bot", 5), ("gustos_usuario", 6), ("chiste", 7),
    ("cuento", 6), ("dato", 12), ("suma", 7), ("gracias", 4), ("ayuda", 3), ("no_se", 4),
    ("hora_tiempo", 2), ("cariño", 3), ("preguntar_al_usuario", 3),
]


def conversacion(r, cuentos):
    c = Charla(r, cuentos)
    if r.random() < 0.7:
        c.saludo()
    metodos, pesos = zip(*INTENCIONES)
    for _ in range(r.randint(1, 5)):
        getattr(c, r.choices(metodos, pesos)[0])()
    if r.random() < 0.35:
        c.despedida()
    return c.turnos


def cuentos_cortos(textos, r, n=4000, max_chars=320):
    """Primer parrafo de cuentos reales, en una linea: el bot los cuenta enteros."""
    out = []
    for t in textos:
        p = t.strip().split("\n")[0].strip()
        if 60 <= len(p) <= max_chars:
            out.append(p)
        if len(out) >= n:
            break
    return out


if __name__ == "__main__":
    r = random.Random(1)
    demo = ["Érase una vez un gato llamado Tom que vivía en una casa azul. Un día encontró una pelota roja."]
    for _ in range(4):
        for u, b in conversacion(r, demo):
            print("U:", u)
            print("B:", b)
        print("---")


INTENCIONES_HOGAR = [m for m, _ in INTENCIONES if m not in ("dar_nombre", "recordar_nombre", "preguntar_al_usuario")]
PESOS_HOGAR = [w for m, w in INTENCIONES if m in INTENCIONES_HOGAR]


def turnos_charla(r, cuentos):
    """Uno o dos turnos de charla sueltos, para mezclarlos con la domotica."""
    c = Charla(r, cuentos)
    if r.random() < 0.25:
        c.saludo()
    else:
        getattr(c, r.choices(INTENCIONES_HOGAR, PESOS_HOGAR)[0])()
    if r.random() < 0.08:
        c.despedida()
    return c.turnos
