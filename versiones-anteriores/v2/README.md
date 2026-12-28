# Asistente de Voz Smart Home — ESP32-S3 (v2)

Convierte un **ESP32-S3 + micrófono INMP441** en el cerebro de la casa: escucha,
transcribe con **wit.ai**, interpreta la orden y actúa sobre **dispositivos reales
conectados a sus GPIO** (LEDs, bombillos, tiras RGB, motores, cortinas). Todo se
configura desde una **interfaz web moderna alojada en la propia placa**.

```
Voz → wit.ai → Texto → Motor de comandos → Dispositivo → Capacidad → GPIO/PWM → Web
```

> «Casita, pon la tira de la sala en cian al 70 %» → `Tira sala · color cian (0,255,255) al 70%` ✓

---

## 1. Qué cambia respecto a la v1

| | v1 | v2 |
|---|---|---|
| Interfaz | página de configuración | app Smart Home: Panel, Asistente, Dispositivos, Ajustes |
| Salida | publicaba `brillo`/`luz` por MQTT | controla GPIO/PWM reales; MQTT queda opcional |
| Dispositivos | fijo en el código | genéricos: tipo + capacidades + GPIO, creados desde la web |
| Comandos | comparación de frases | intención + entidades + capacidades |
| Voz | en `loop()`: la web se congelaba al grabar | **tarea FreeRTOS propia** (core 1); la web nunca se bloquea |
| Persistencia | NVS | NVS (credenciales) + **LittleFS** (dispositivos, JSON) |
| GPIO | — | mapa del S3 con reservados, ocupados y presupuesto PWM |

**Lo que se conserva tal cual** (ya funcionaba): pipeline de audio (I2S, filtro DC,
VAD adaptativo, pre-buffer, corte por silencio, descarte de ruido), cliente wit.ai
con conexión reutilizada, conexión WiFi con diagnóstico y portal cautivo, mDNS,
LED RGB de estado, `/audio.wav` para escuchar lo grabado. Además usa **las mismas
claves NVS** que la v1: al actualizar, la placa conserva WiFi, token y wake word.

---

## 2. Compilar y subir

Arduino IDE, placa **ESP32S3 Dev Module**, core esp32 **2.0.17**:

| Opción | Valor | Por qué |
|---|---|---|
| USB CDC On Boot | **Disabled** | el serie sale por el puente UART (COM16) |
| PSRAM | **OPI PSRAM** | buffer de audio y JSON |
| **Partition Scheme** | **Minimal SPIFFS (1.9MB APP with OTA/190KB SPIFFS)** | la v2 ocupa 1,07 MB; la partición por defecto (1,2 MB) se queda corta con el 73 % ya ocupado en v1. 190 KB de LittleFS sobran para `devices.json` |

Librerías: **ArduinoJson 7**, **Adafruit MQTT Library**. LittleFS y WebServer vienen en el core.

```
arduino-cli compile -u -p COM16 --fqbn "esp32:esp32:esp32s3:PSRAM=opi,CDCOnBoot=default,PartitionScheme=min_spiffs" AsistenteVozESP32S3_v2
```

Si editas la web (`web/index.html`) regenera el archivo embebido antes de compilar:

```
python tools/build_web.py      # -> web_ui.h (gzip, ~13 KB)
```

---

## 3. Arquitectura

```
AsistenteVozESP32S3_v2/
├── AsistenteVozESP32S3_v2.ino   setup/loop: une los módulos
├── config.h                     pines, tiempos, límites
├── gpio_map.h                   tabla de GPIO del ESP32-S3 (qué se puede usar y por qué no)
├── settings.h/.cpp              credenciales y ajustes → NVS
├── net.h/.cpp                   WiFi STA/AP, escaneo asíncrono, mDNS, prueba wit.ai, MQTT
├── voice.h/.cpp                 micrófono + VAD + wit.ai en una tarea FreeRTOS
├── devices.h/.cpp               modelo genérico, GPIO/PWM, LittleFS
├── colors.h                     diccionario de colores → RGB (ampliable)
├── text_utils.h                 normalización, números hablados, distancia de edición
├── command_engine.h/.cpp        texto → intención → dispositivo → capacidad → acción
├── api.h/.cpp                   servidor HTTP + API REST
├── web/index.html               interfaz (fuente legible)
├── web_ui.h                     interfaz comprimida (generado)
└── tools/build_web.py           genera web_ui.h
```

### 3.1 Dos hilos, una cola

```
 core 0  driver WiFi · lwIP (tareas del sistema, alta prioridad)

 core 1  ┌──────────────── tarea "voz" ────────────────┐
         │ I2S → VAD → grabar → wit.ai → texto          │──cola──┐
         └──────────────────────────────────────────────┘        ▼
         ┌──────────────── loop() ─────────────────────────────────────────┐
         │ servidor HTTP · motor de comandos · dispositivos · WiFi · MQTT  │
         └─────────────────────────────────────────────────────────────────┘
```

> **Por qué la tarea de voz va en el core 1 y no en el 0.** La primera versión la
> fijaba al core 0 y wit.ai devolvía `HTTP -1` / `-3 send payload failed` y a veces
> `400 No request body provided`: el handshake TLS pasaba, pero la subida de 160 KB
> de audio se atascaba porque en el core 0 competía con el driver WiFi y lwIP. En el
> core 1 (donde corría todo en la v1) la subida va fluida. El `loop()` además cede
> CPU con `delay(1)`.

La tarea de voz **nunca toca los dispositivos**: entrega el texto por una cola y el
`loop()` lo ejecuta. Así no hay dos hilos escribiendo GPIO ni el archivo de
dispositivos a la vez, y la web responde aunque la placa esté grabando o subiendo
audio (en v1 se congelaba ~3 s por comando).

### 3.2 Por qué servidor síncrono + sondeo, y no AsyncWebServer/WebSocket

- La web sondea `/api/status` **una vez por segundo** (~1,5 KB). Para un único
  usuario en la LAN es irrelevante; un WebSocket ahorraría bytes que no hacen falta.
- ESPAsyncWebServer + AsyncTCP 1.1.4 sobre el core 2.0.17 tiene fallos conocidos de
  estabilidad (watchdog, cierres bajo carga), y en este PC hay **dos versiones
  instaladas a la vez** (3.1.0 y 3.7.7), que chocan al compilar.
- El servidor síncrono del core es el que ya funcionaba en la v1. El problema real
  de bloqueo era la grabación en `loop()`, y eso se resolvió con la tarea de voz.

Si en el futuro hay varios clientes simultáneos o se quiere audio en vivo, el salto
a WebSocket es local a `api.cpp` + `index.html`; el resto no cambia.

### 3.3 Persistencia: NVS + LittleFS, y por qué

| Dato | Dónde | Motivo |
|---|---|---|
| WiFi, token wit.ai, MQTT, wake word | **NVS** (`Preferences`) | pocos valores, pequeños, cambian casi nunca; NVS reparte el desgaste por clave y se puede cifrar. Mismas claves que la v1. |
| Dispositivos (config + último estado) | **LittleFS** `/devices.json` | estructura variable y anidada (pines, capacidades, estado); en JSON se lee y depura a mano. |

Escritura **diferida y atómica**: cualquier cambio marca "sucio" y se escribe **3 s
después del último cambio** en `devices.json.tmp`, que se renombra al final. Mover
un slider 20 veces produce **una** escritura, y un corte de luz a mitad nunca deja
el archivo corrupto. Si el JSON no se puede leer, se ignora y se arranca vacío (no
se cuelga).

### 3.4 Modelo de dispositivo

```json
{ "id": 3, "name": "Tira sala", "type": "strip", "caps": 7,
  "pins": [7, 8, 9], "invert": false,
  "state": { "on": true, "bri": 70, "r": 0, "g": 255, "b": 255, "pos": 0, "spd": 100, "dir": false } }
```

`caps` es una máscara: `power=1 · brightness=2 · color=4 · speed=8 · direction=16 · position=32`.

| Tipo | Pines (en orden) | Capacidades permitidas | PWM |
|---|---|---|---|
| `led` | salida | power, brightness | 1 si tiene brillo |
| `bulb` | salida | power, brightness | 1 si tiene brillo |
| `rgb` | rojo, verde, azul | power, brightness, color | 3 |
| `strip` | rojo, verde, azul | power, brightness, color | 3 |
| `motor` | PWM/enable, dirección | power, speed, direction | 1 si tiene velocidad |
| `curtain` | abrir, cerrar | power, position | 0 (relés, por tiempo) |
| `custom` | salida, dirección, extra 1, extra 2 | todas | según capacidades |

El motor de comandos **solo mira `caps`**, nunca el tipo: al crear "Luz habitación"
con power+brightness ya responde a *enciende, apaga, pon al 60 %, sube, baja* sin
programar nada. Si le das color, entiende *azul, cian, morado…* automáticamente.

**Cortina:** se mueve por tiempo (recorrido completo = 10 s, `setPosition` en
`devices.cpp`). *Posición 40 %* = activar el relé de abrir/cerrar durante la fracción
del recorrido. Sin finales de carrera es la forma correcta con dos relés.

**Tira RGB:** es una tira **analógica** de 12 V (3 MOSFET, un PWM por color). Las tiras
**direccionables** (WS2812/NeoPixel) necesitan otro driver (RMT) y no están en esta
versión; el tipo `custom` + una librería NeoPixel es el punto de extensión.

### 3.5 GPIO del ESP32-S3 (`gpio_map.h`)

| Clase | GPIO | Motivo |
|---|---|---|
| ✕ Reservado | 0, 3, 45, 46 | strapping: cambian el modo de arranque |
| ✕ Reservado | 19, 20 | USB nativo |
| ✕ Reservado | 26–32 | bus SPI del flash |
| ✕ Reservado | 33–37 | PSRAM octal (módulos N8R8/OPI, como este) |
| ✕ Reservado | 43, 44 | UART0: la consola que ves en COM16 |
| ⚙ Sistema | 4, 5, 6 | micrófono I2S |
| ⚙ Sistema | 48 | LED RGB de estado |
| ⚠ Con nota | 38 (en algunas placas es el LED), 39–42 (JTAG, usables si no depuras) | |
| ✓ Recomendado | **1, 2, 7–18, 21, 47** | |

Reglas que aplica el firmware (no solo la web): un GPIO reservado o de sistema **no
se puede asignar**; uno en uso por otro dispositivo tampoco (la web lo muestra
deshabilitado con el nombre de quien lo usa); no se puede repetir un pin dentro del
mismo dispositivo; y el total de canales **PWM no puede pasar de 8**, que es el
límite físico del LEDC del S3 (cada RGB gasta 3). Al eliminar o editar un
dispositivo, sus pines y canales se liberan al instante.

### 3.6 Motor de comandos (`command_engine.cpp`)

1. **Normalizar**: minúsculas, sin tildes, sin puntuación (`"¡Pon la Luz al 70%!"` → `pon la luz al 70 %`).
2. **Entidades**: número (cifras o «setenta y cinco»), *máximo/mínimo/mitad*, color
   (diccionario), *todo/todas*.
3. **Intención** por vocabulario: `enciende/prende/activa` → ON · `apaga` → OFF ·
   `abre/cierra` · `sube/aumenta` · `baja/reduce` · `pon/cambia/deja` → SET ·
   `deten/para` → STOP · `invierte/reversa` → dirección. Un color sin verbo también es SET.
4. **Dispositivo**: cada uno se puntúa con las palabras dichas (nombre exacto +3,
   nombre con una letra de error +2, alias del tipo como *luz, tira, cortina,
   ventilador* +1). Los que **no tienen la capacidad** que la intención necesita se
   descartan. Empate → «hay varios, di el nombre completo». Sin coincidencias pero
   solo uno puede hacerlo → ese.
5. **Ejecutar** sobre la capacidad. «Sube» en una cortina es *abrir*; en un bombillo es *+20 % brillo*.

Ejemplos que entiende:

| Dices | Resultado |
|---|---|
| «enciende la luz de la sala» | Luz sala · encender |
| «pon la luz de la sala al 60 %» | Luz sala · brillo 60% |
| «pon la tira rgb en cian» | Tira sala · color cian (0,255,255) |
| «cambia la luz a morado al 40» | color morado al 40% |
| «abre la cortina» / «pon la cortina al 40 %» | posición 100% / 40% |
| «aumenta el brillo de la sala» | brillo +20 |
| «apaga todo» | todos los dispositivos · apagar |
| «ventilador al máximo» | velocidad 100% |

Para ampliar: un color = una fila en `colors.h`; un verbo = una fila en `VOCAB`;
un alias de tipo = una fila en `ALIAS`.

---

## 4. Interfaz web

`http://vozagente.local` (o la IP que muestra el serie). Tema oscuro por defecto,
claro con el botón ◐. Responsive: menú inferior en móvil, lateral en escritorio.

- **Panel** — micrófono grande (*Hablar ahora* escucha sin wake word), estado del
  ESP32/WiFi/wit.ai/dispositivos, **último comando** (texto → interpretación →
  estado ✓/✕) y control rápido de todos los dispositivos.
- **Asistente** — estado animado (esperando / escuchando / procesando / ejecutando /
  error), el flujo *Voz → wit.ai → Texto → Interpretación → Dispositivo → Acción*
  iluminándose, **probar un comando escribiendo** (sin hablar), historial, vúmetro,
  *Grabar 5 s y escuchar*, recalibrar ruido.
- **Dispositivos** — tarjetas con controles según capacidades (interruptor, brillo,
  selector de color + paleta, posición con abrir/detener/cerrar, velocidad, dirección),
  contador PWM, y el **asistente de 4 pasos**: tipo → nombre → capacidades → GPIO.
  Eliminar pide confirmación y libera los GPIO.
- **Ajustes** — WiFi (estado, escaneo con señal y seguridad, conectar con prueba en
  vivo, cambiar de red), wit.ai (token nunca se muestra entero: solo «…últimos 4»,
  probar conexión), voz (wake word), MQTT opcional, sistema (mapa de GPIO, reiniciar).

Mientras la placa está en modo portal (WiFi `Asistente-Voz`, `http://192.168.4.1`)
se sirve la misma interfaz con un aviso arriba.

---

## 5. API

| Método | Ruta | Cuerpo / respuesta |
|---|---|---|
| GET | `/api/status` | estado global: wifi, asistente, dispositivos, historial |
| GET | `/api/devices` | lista |
| POST | `/api/devices` | `{name,type,caps,pins[],invert}` → `{id}` |
| PUT | `/api/devices/{id}` | mismo cuerpo |
| DELETE | `/api/devices/{id}` | |
| POST | `/api/devices/{id}/state` | `{on}` `{bri}` `{r,g,b}` `{pos}` `{spd}` `{dir}` `{stop:true}` |
| GET | `/api/gpio` | pines + ocupación + tipos y roles |
| GET | `/api/wifi/scan?start=1` · `/api/wifi/scan` | inicia · `{scanning}` o `{networks[]}` |
| POST | `/api/wifi/connect` | `{ssid,pass}` → prueba en segundo plano |
| GET | `/api/wifi/test` | `{state: connecting/connected/failed, msg}` |
| POST | `/api/wifi/disconnect` | olvida la red y reinicia en portal |
| GET/PUT | `/api/settings` | `{wit,witLang,aioUser,aioKey,wake,requireWake}` |
| POST | `/api/wit/test` | `{ok,msg}` |
| POST | `/api/assistant/listen` · `record` · `recalibrate` | |
| POST | `/api/assistant/command` | `{text}` → resultado del motor |
| GET | `/audio.wav` | última grabación (soporta `Range`, Safari) |
| POST | `/api/system/restart` | |

Errores siempre como `{ "ok": false, "error": "motivo" }` con HTTP 400/404.

---

## 6. Conectar hardware (ejemplos)

| Dispositivo | Circuito | Pines en el asistente |
|---|---|---|
| LED | GPIO → resistencia 220 Ω → LED → GND | salida |
| Bombillo 12 V / tira de un color | GPIO → MOSFET lógico (IRLZ44N, gate) · fuente 12 V · GND común | salida |
| Bombillo 110/220 V | GPIO → **módulo relé** (marca *invertida* si es activo en bajo) | salida |
| Tira RGB 12 V | 3 × MOSFET (uno por color), ánodo común a +12 V | rojo, verde, azul |
| Motor DC | driver L298N/TB6612: PWM → ENA, dirección → IN1 (IN2 negado) | PWM, dirección |
| Cortina | 2 relés (abrir / cerrar) al motor de la cortina | abrir, cerrar |

Nunca conectes cargas directamente al GPIO (máx. ~20 mA a 3,3 V). Masa común entre
la fuente de los dispositivos y la placa.

---

## 7. Seguridad y robustez

- Toda entrada de la API se valida en el firmware (no solo en la web): nombre,
  tipo, capacidades permitidas, rangos 0–100, RGB 0–255, GPIO asignable/libre/no
  repetido, presupuesto PWM.
- `devices.json` se escribe de forma atómica y diferida; si está corrupto se ignora.
- Ningún `delay()` en el camino de la web; la voz corre en otra tarea.
- WiFi: reconexión automática cada 15 s; el motivo del fallo se guarda y se muestra.
- wit.ai: si no responde, el ciclo termina con *error* y el asistente sigue vivo;
  «Probar conexión» distingue token inválido (401) de falta de red.
- El token de wit.ai solo sale de la placa como «…últimos 4 caracteres».
- La interfaz no tiene autenticación: está pensada para tu LAN. No la expongas a
  internet abriendo puertos en el router.

---

## 8. Problemas comunes

| Síntoma | Qué hacer |
|---|---|
| "Sketch too big" al compilar | falta la partición **Minimal SPIFFS** (ver §2) |
| El asistente está *apagado* (ámbar) | falta WiFi o el token de wit.ai: Ajustes |
| «No entendí el dispositivo» | di su nombre tal como lo escribiste; nombres cortos y distintos |
| «Sin canales PWM» | 8 máximo; un RGB usa 3. Quita brillo a LEDs que no lo necesiten |
| El GPIO no aparece en la lista | es reservado o de sistema; mira el mapa en Ajustes → Sistema |
| La cortina no llega al punto | ajusta el recorrido (`travelMs` en `setPosition`) al tiempo real de tu motor |
| No reconoce la wake word | mira *Historial* / serie: usa la grafía que devuelve wit.ai |
| Micrófono muerto (`pico crudo 0`) | cableado: SD→4, SCK→5, WS→6, VDD→3V3, GND, **L/R→GND** |
