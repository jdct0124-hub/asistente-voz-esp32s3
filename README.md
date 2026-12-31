# Asistente de Voz Smart Home — ESP32-S3 (v5)

> **v5: un solo código para los dos perfiles** y el paso de prototipo a producto
> (ver [`docs/AUDITORIA_COMERCIAL.md`](docs/AUDITORIA_COMERCIAL.md), sección 9).
>
> | Perfil | Qué es | Compilar |
> |---|---|---|
> | `voz` (`CON_LLM=0`) | voz + reglas, sin LLM (lo que era la v3) | `tools\compilar.ps1 -Perfil voz -Puerto COM5` |
> | `llm` (`CON_LLM=1`) | además Jarvis, el LLM en la placa (lo que era la v4) | `tools\compilar.ps1 -Perfil llm -Puerto COM5` y `tools/grabar_modelo.py COM5` |
>
> Novedades de la v5:
> - **Web con PIN:** la web pide el PIN de 6 cifras que muestra la pantalla (QR y Ajustes → Seguridad). Las sesiones van en una cookie `HttpOnly; SameSite=Strict`, y con el `Content-Type` JSON obligatorio y la comprobación del origen se corta el CSRF. `/audio.wav` y «grabar 5 s» solo existen con `MODO_SERVICIO=1`.
> - **TLS de verdad:** wit.ai, Adafruit IO (ahora MQTT por el 8883) y la OTA comprueban el certificado contra las CAs del core. Los búferes de mbedTLS van a la PSRAM.
> - **OTA firmada con vuelta atrás:** paquetes `.avota` (ECDSA P-256, `tools/firmar_ota.py`), desde la web o desde una URL HTTPS. Si la versión nueva se cae antes de 60 s, vuelve la anterior.
> - **Robustez:**
>   - watchdog de 20 s en `loop()` y en la voz;
>   - **modo seguro** tras 3 reinicios malos seguidos, y causas de reinicio guardadas;
>   - arranque sin esperar a la WiFi.
> - **Salidas seguras:** tras un corte de luz todo arranca **apagado**, salvo los equipos marcados «recuperar último estado». Además el nivel de reposo se escribe antes de configurar el pin, así que los relés activos en bajo ya no dan un pulso.
> - **Portal con clave WPA2** propia de cada placa (en la pantalla). Se cierra solo a los 10 min si hay red guardada y nadie lo usa.
> - **Restablecer de fábrica** (Ajustes, web o BOOT 10 s), **número de serie**, **prueba de fábrica** (`/fabrica` por serie).
> - **Motor de órdenes con tests en el PC**:
>   - ya no cambia *otro* equipo cuando el nombrado no puede hacer la orden;
>   - «todas las luces» ya no enciende el ventilador;
>   - entiende los colores en femenino.
> - Una sola publicación MQTT (`Devices::onChange`), con el nivel real y como mucho una por segundo.
> - Tests del PC: `sh test/host/run_tests.sh` (los dos perfiles). Integración continua en `.github/workflows/ci.yml`.
> - Producción, privacidad y manual: [`docs/PRODUCCION.md`](docs/PRODUCCION.md), [`docs/PRIVACIDAD.md`](docs/PRIVACIDAD.md), [`docs/MANUAL.md`](docs/MANUAL.md).
>
> Particiones v5: `app0`/`app1` (OTA), `spiffs` igual que antes (se conservan los equipos), `model` (WakeNet, 1 MB) y `llm` (2,9 MB, en `0xD10000`). **Con el perfil `llm`, vuelve a grabar el modelo** con `tools/grabar_modelo.py`, porque la partición se movió.

# Documentación de la v4 (sigue vigente)

> **Última sesión:** [`docs/SESION_2026-12-31.md`](docs/SESION_2026-12-31.md).
>
> **Para retomar el trabajo:** lee [`docs/CONTINUAR_MEJORAS.md`](docs/CONTINUAR_MEJORAS.md): estado, cómo compilar y probar, reglas y pendientes.

La v3 entera (voz con «Jarvis», wit.ai, dispositivos en GPIO, web, MQTT) más:

- **Pantalla táctil ILI9341** con cuatro pestañas, lo mismo que la web:
  **Chat** (estilo WhatsApp: lo que dijiste y lo que hizo Jarvis), **Equipos**
  (interruptores, brillo, velocidad, posición y colores), **Estado** (el Panel:
  micrófono, WiFi, wit.ai, última orden, memoria) y **Ajustes**.
- **Jarvis, un modelo de lenguaje de ~2 M de parámetros que corre en la placa**
  y entiende frases libres en español: *«está muy oscuro en la cocina»*,
  *«tengo calor»*, *«me voy a dormir»*, *«apaga todo menos la sala»*,
  *«ponla en azul»* (refiriéndose a lo anterior). Las traduce a órdenes que
  ejecuta el mismo `command_engine` de v3; si no es una orden, charla.

```
«Jarvis» (WakeNet, en la placa) → 6 s de orden → wit.ai → texto
     → Jarvis (LLM en la placa, con tus dispositivos y cuáles están encendidos)
          ├─ "<c> enciende Luz cocina" → command_engine → GPIO   (✓ / ✗ en la pantalla)
          └─ "¡De nada!"                → burbuja de charla
```

## 1. Antes de grabar: dos dispositivos cambian de pin

La pantalla usa los GPIO **9 a 16 y 21** (los de `ld2450_radar_screen`). En v3
tu **Lampara** usaba el **GPIO 9** y el **Motor uno** el **GPIO 11**: no
pueden compartir cable con la pantalla. Al arrancar, v4 no carga los
dispositivos que usen esos pines, guarda una copia de `devices.json` en
`/devices_v3_backup.json` y lo avisa en **Estado** y por serie. Muévelos a
pines libres y vuelve a configurarlos en la web, por ejemplo:

| Dispositivo | v3 | v4 (sugerido) |
|---|---|---|
| Lampara (RGB) | 9, 8, 18 | **7**, 8, 18 |
| Motor uno | 2, 11 | 2, **17** |

Libres y seguros: 1, 2, 7, 8, 17, 18, 38 a 42. El micrófono (4/5/6) y el LED (48) no cambian.

| Pantalla ILI9341 + táctil | GPIO |
|---|---|
| SCK / MOSI / MISO (compartidos) | 12 / 11 / 13 |
| TFT CS / DC / RST | 10 / 14 / 9 |
| Táctil T_CS / T_IRQ | 15 / 16 |
| microSD CS (sin uso) | 21 |
| VCC y LED | 3V3 |

## 2. Grabar

1. **Firmware** (ESP32S3 Dev Module, PSRAM OPI, Flash 16 MB, USB CDC On Boot
   desactivado; el `partitions.csv` de esta carpeta se usa solo):

   ```sh
   arduino-cli compile -u -p COM16 --fqbn "esp32:esp32:esp32s3:PSRAM=opi,CDCOnBoot=default,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB" .
   ```

2. **Modelo de Jarvis** en la partición `llm` (una vez, o al reentrenar):

   ```sh
   python tools/grabar_modelo.py COM16
   ```

3. WakeNet (`tools/flash_models.ps1`) solo si la partición `model` está vacía:
   v4 no la mueve, así que lo grabado con v3 sigue valiendo.

Particiones: v3 no usa OTA, así que `app1` pasa a ser `llm` (3 MB, pesos int8).
`spiffs` (tus dispositivos) y `model` (WakeNet) **no se mueven**.

## 3. Uso

- Di **«Jarvis»** y la orden, como en v3. La pantalla muestra lo que entendió
  wit.ai (marca **VOZ**), y la respuesta con **✓** o **✗**, y debajo **LLM 92 %**
  (orden del modelo, con su confianza) o **reglas** (la resolvió el motor de v3).
- El micrófono verde de la cabecera es «Hablar ahora».
- El icono de **QR** de la cabecera (en todas las pestañas) abre un QR con
  `http://<IP de la placa>` y el aviso «Debe estar conectado a: <red WiFi>»: al
  escanearlo con el móvil se abre la web. En modo portal muestra la red
  `Asistente-Voz` y `192.168.4.1`. Toca la pantalla para volver. También `/ir qr`.
- También puedes **escribir** con el teclado táctil o por el **monitor serie** (115200).
- **Confianza mínima** (Ajustes, 60 % por defecto): si el modelo está menos
  seguro, se prueban antes las reglas de v3. Con «Interpretar con el modelo»
  apagado, todo va por las reglas, como en v3.
- La hora sale de NTP (zona horaria en Ajustes, UTC−5 por defecto).

Monitor serie: cualquier línea va al chat. `/ayuda` lista las órdenes (`/llm on|off`,
`/conf 0.6`, `/escucha`, `/estado`, `/ir equipos`, `/captura`…). Los atajos de v3
siguen: `m` (test del micrófono), `c` (recalibrar), `r` (reiniciar).

## 4. Qué es Jarvis (y qué no)

- Un Llama de llama2.c (Karpathy, MIT): 4 capas, dim 192, 6 cabezas (2 de KV),
  contexto de 256 tokens, vocabulario de 2048 piezas entrenado en español.
  **1,97 M de parámetros, 2,1 MB en int8.** Corre en el core 0 con prioridad 1,
  por debajo de WakeNet (prioridad 5): nunca le roba la palabra de activación.
- Conserva la conversación (la caché KV), así entiende *«apágala»* o *«un poco más»*.
- Sabe de **tu casa**: el firmware le pasa en cada turno la lista de
  dispositivos (`nombre:tipo`) y cuáles están encendidos.
- **No sabe de todo.** Se entrenó con conversaciones sintéticas de domótica y
  charla sencilla (saludos, chistes, cuentos cortos, datos simples). Fuera de
  eso responde frases genéricas. Puede equivocarse: por eso las reglas de v3
  siguen detrás y cada orden dice si la resolvió el modelo o las reglas.

### 4.1 Reentrenar

Todo está en `entrenamiento/` (Python + JAX, en CPU; ~1 h):

```sh
cd entrenamiento
python preparar_datos.py          # escenas de domótica + charla + cuentos, tokenizador
python entrenar.py                # entrena, mide el acierto exacto y exporta a ../models
python ../tools/grabar_modelo.py COM16
```

- `domotica.py`: genera las casas y conversaciones (frases directas, indirectas,
  pronombres, ambigüedad, «todo menos…», estado). **Para enseñarle frases nuevas, añádelas aquí.**
- `dialogos.py`: la charla.
- Los datos van a `C:/Users/home/llm_train_data` (fuera de OneDrive).

### 4.2 Pruebas en el PC

```sh
sh test/host/run_tests.sh                        # 237 comprobaciones
python test/host/comparar_jax.py <logits.exe>    # el modelo de JAX == el C++ de la placa
```

El C++ del modelo se compara **carácter a carácter** con `run.c` y `runq.c` de
llama2.c, y el modelo de entrenamiento (JAX) con el C++ de la placa (diferencia
< 1e-5 en float).

---

# Documentación de v3 (sigue vigente)


Convierte un **ESP32-S3 + micrófono INMP441** en el cerebro de la casa: escucha,
transcribe con **wit.ai**, interpreta la orden y actúa sobre **dispositivos reales
conectados a sus GPIO** (LEDs, bombillos, tiras RGB, motores, cortinas). Todo se
configura desde una **interfaz web moderna alojada en la propia placa**.

```
Voz → wit.ai → Texto → Motor de comandos → Dispositivo → Capacidad → GPIO/PWM → Web
```

> «Alexa… pon la tira de la sala en cian al 70 y apaga el ventilador» →
> `Tira sala · color cian al 70%` ✓ · `Ventilador · apagar` ✓

---

## 0. Qué trae la v3 (sobre la v2)

| | v2 | v3 |
|---|---|---|
| Palabra de activación | «casita» vía wit.ai (cada activación = una petición a internet) | **«Jarvis» detectada en la placa con ESP-SR/WakeNet, 100 % offline** («Hi ESP» también activa); solo la orden va a wit.ai. Modo online (palabra propia) y sin palabra siguen disponibles |
| Varias órdenes | una por frase | «prende el bombillo **y** apaga el motor», «enciende la luz **y ponla** al 50», «apaga la luz **y el motor**» |
| Vocabulario | ~45 verbos | + ilumina, alumbra, dale, quita, mata, corta, arranca, atenúa, oscurece, a tope, más fuerte / más suave, un poco más… y pronombres pegados: *apágala, enciéndeme, súbelo, bájale* |
| Grupos | «apaga todo» | + plurales por tipo: «apaga las luces», «abre las cortinas», «para los motores» |
| Core | esp32 2.0.17 | **esp32 3.3.x** (obligatorio para ESP-SR); wrappers para que el mismo código compile en ambos |
| Flash | compilada como 4 MB | la placa tiene **16 MB**: se usa un esquema con partición `model` para los modelos de voz |

### 0.1 Por qué «Jarvis» y no «casita»

WakeNet reconoce **solo palabras entrenadas de fábrica por Espressif** (Alexa, Hi ESP,
Jarvis, Computer, Sophia, Mycroft, Hey Willow, Hi Lexin…). Entrenar una nueva es un
servicio comercial de Espressif; no existe ninguna en español. Por eso el modo offline
usa «Jarvis» (se probó «Alexa» primero y se retiró porque despertaba también al Echo de
casa; sigue en `models/wn9_alexa` por si se quiere volver). Si prefieres una palabra propia
(«casita») está el **modo online**: la reconoce wit.ai junto con la orden, como en la v2,
a cambio de una petición por activación.

**Sensibilidad.** Los modelos traen un umbral pensado para pronunciación inglesa (0,63).
En *Ajustes → Palabra de activación → Sensibilidad* hay tres niveles: **alta (0,55,
por defecto)**, normal (la del modelo) y baja (0,80, si se activa sola). Pronuncia
«YAR-vis» claro, a menos de ~2 m.

**Ventana de orden.** Tras la palabra el LED pasa a cyan y tienes 6 s. En esa ventana el
VAD es mucho más permisivo (umbral ≈ 3× el ruido de fondo, mínimo 120, 2 bloques) porque
ya sabemos que vas a hablar: una orden dicha en voz normal a 2 m se captura aunque en
reposo no llegaría al umbral. Si repites «Jarvis» dentro de la ventana, se reinicia.

### 0.2 Flujo en modo offline

```
micrófono ─► AFE (AGC) ─► WakeNet «Jarvis» / «Hi ESP»  (todo en la placa)
                                                    │ detectada
                                                    ▼
                                    LED cyan · VAD graba la orden · wit.ai · motor de comandos
```

El AFE de ESP-SR además limpia el audio, así que lo que llega a wit.ai suena mejor que en v2.

---

### 0.3 Interfaz (rediseño v3.1)

- **Iconos SVG de línea** (sprite `<symbol>` inline, `currentColor`): sin emojis, mismo
  trazo en todas las vistas y se adaptan al tema claro/oscuro. Añadir uno es una línea
  en el sprite y `I('nombre')` en JS.
- **Barra lateral contraíble** en escritorio (≥900 px): botón *Contraer* abajo, queda
  en 72 px solo con iconos; la elección se recuerda en `localStorage`. En móvil sigue
  siendo barra inferior.
- **Selector de color para RGB y tiras**: paleta de **39 colores con nombre** (los
  mismos que entiende la voz en `colors.h`: coral, ámbar, esmeralda, turquesa, índigo,
  lavanda, fucsia, blanco cálido/neutro/frío, marfil…), vista previa con nombre y hex,
  y un panel *Color personalizado* con rueda de tono, selector del navegador y
  valores R/G/B numéricos con *Aplicar*.
- La tarjeta del dispositivo se **tiñe con el color actual** cuando está encendido.
- Enlaces directos por `#panel · #asis · #devs · #conf`.
- Capturas reales en `docs/` (escritorio, dispositivos, móvil, ajustes).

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

Requiere **core esp32 3.3.x** (ESP-SR no existe en 2.0.17). Arduino IDE, placa
**ESP32S3 Dev Module**:

| Opción | Valor | Por qué |
|---|---|---|
| USB CDC On Boot | **Disabled** | el serie sale por el puente UART (COM16) |
| PSRAM | **OPI PSRAM** | audio, modelos de WakeNet y JSON |
| **Flash Size** | **16MB (128Mb)** | la placa tiene 16 MB (`esptool flash_id`) |
| **Partition Scheme** | **16M Flash (3MB APP/9.9MB FATFS)** | solo fija el tamaño máximo (3 MB); el reparto real lo pone el `partitions.csv` del sketch, que incluye la partición `model` |

Librerías: **ArduinoJson 7**, **Adafruit MQTT Library**, **Adafruit ILI9341** / **Adafruit GFX** y **PantallaUI** (en `Documentos/Arduino/libraries/PantallaUI`: la letra suavizada, los iconos y las formas de la pantalla, portados de la Calculadora_S3). ESP-SR, LittleFS y WebServer vienen en el core.

**Novedades de la interfaz (v3.3 / v4.1):** letra DejaVu suavizada y proporcional en todas las pantallas, iconos vectoriales nuevos, Equipos como tarjetas (toque = encender/apagar, `›` o mantener pulsado = detalle, deslizador en vivo, colores de 26 px), y **Ajustes → Red WiFi** para elegir la red y escribir la contraseña en la pantalla (oculta, con ojo y teclado `#+=`). La red nueva se prueba antes de guardarla: si falla, la anterior sigue guardada. La conexión WiFi ya no bloquea `loop()` (antes hasta ~48 s con el router caído).

**Novedades (v3.4 / v4.2):** **Ajustes → Apariencia** con modo claro, oscuro o automático (oscuro de 19:00 a 07:00), 6 colores principales y **reloj en reposo** (nunca, 30 s … 10 min: hora grande, fecha, red y equipos encendidos; un toque o «Jarvis» lo despiertan). **Ajustes → Rutinas**: hasta 8, con hasta 6 órdenes cada una; se lanzan a su hora, con ▶, desde la fila de Equipos o diciendo su nombre («buenas noches»).

**Novedades (v3.5 / v4.3):** **agregar equipos desde la pantalla** (Equipos → «Agregar equipo»: tipo, nombre y pines, ofreciendo solo los GPIO libres y seguros; valida lo mismo que la web) y **borrarlos** desde su detalle (pide confirmación). El tipo Personalizado y cambiar los pines siguen en la web.

```
# firmware
arduino-cli compile -u -p COM16 --fqbn "esp32:esp32:esp32s3:PSRAM=opi,CDCOnBoot=default,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB" AsistenteVozESP32S3_v3

# modelos de voz: UNA sola vez (viven en su propia particion, las subidas no la tocan)
powershell -ExecutionPolicy Bypass -File toolslash_models.ps1 COM16

# si editas la web
python tools/build_web.py
```

Al arrancar debe verse `[wake] WakeNet listo: Jarvis (wn9_jarvis_tts)`. Si sale
`no hay modelos en la particion "model"`, falta el paso de los modelos.

### 2.1 Particiones (`partitions.csv`, 16 MB)

| Partición | Offset | Tamaño | Uso |
|---|---|---|---|
| nvs | 0x9000 | 20 KB | WiFi, token, ajustes (mismas claves que v1/v2) |
| app0 / app1 | 0x10000 / 0x310000 | 3 MB + 3 MB | firmware (con OTA futura) |
| spiffs | 0x610000 | 6 MB | LittleFS: `devices.json` |
| **model** | **0xC10000** | 3,9 MB | `srmodels.bin` (WakeNet) |

> Al pasar de v2 a v3 la partición de LittleFS cambia de sitio: los dispositivos
> creados en v2 no se conservan (las credenciales sí, van en NVS).

### 2.2 Memoria

ESP-SR carga los modelos en PSRAM pero usa ~40 KB de **RAM interna**, la misma que
mbedTLS necesita (~45 KB contiguos) para el TLS de wit.ai. Por eso el supresor de
ruido WebRTC va desactivado (`ns_init=false`, 24 KB) y el pre-buffer de audio en
PSRAM. Con todo cargado quedan ~125 KB libres y ~60 KB contiguos: margen suficiente,
pero si añades librerías grandes vigila la línea `[voz] heap … bloque interno mayor`.

## 3. Arquitectura

```
AsistenteVozESP32S3_v2/
├── AsistenteVozESP32S3_v2.ino   setup/loop: une los módulos
├── config.h                     pines, tiempos, límites
├── gpio_map.h                   tabla de GPIO del ESP32-S3 (qué se puede usar y por qué no)
├── settings.h/.cpp              credenciales y ajustes → NVS
├── net.h/.cpp                   WiFi STA/AP, escaneo asíncrono, mDNS, prueba wit.ai, MQTT
├── voice.h/.cpp                 micrófono + VAD + wit.ai en una tarea FreeRTOS
├── wake.h/.cpp                  WakeNet (ESP-SR): palabra de activación offline
├── partitions.csv               reparto de los 16 MB con partición "model"
├── models/                      srmodels.bin (Alexa + Hi ESP) y herramienta de empaquetado
├── devices.h/.cpp               modelo genérico, GPIO/PWM, LittleFS
├── colors.h                     diccionario de colores → RGB (ampliable)
├── text_utils.h                 normalización, números hablados, distancia de edición
├── command_engine.h/.cpp        texto → intención → dispositivo → capacidad → acción
├── api.h/.cpp                   servidor HTTP + API REST
├── web/index.html               interfaz (fuente legible)
├── web_ui.h                     interfaz comprimida (generado)
├── tools/build_web.py           genera web_ui.h
├── tools/flash_models.ps1       graba srmodels.bin en la partición model
└── tools/say.ps1 · serial_read.py   pruebas: el PC "habla" por los altavoces y lee el serie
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

### 3.1b Palabra de activación offline (`wake.cpp`)

```
tarea "voz"  ─ I2S 16 kHz ─► Wake::feed()  (bloques de 512 muestras)
tarea "wake" ─ afe->fetch() bloquea ─► WAKENET_DETECTED ─► bandera
tarea "voz"  ─ ve la bandera ─► LED cyan ─► VAD graba la orden ─► wit.ai ─► cola ─► loop()
```

- El AFE de ESP-SR se configura con `afe_config_init("M", …)`: un micrófono, sin
  canal de referencia (no hay AEC porque la placa no reproduce audio).
- `esp_srmodel_filter(models, ESP_WN_PREFIX, "jarvis")` elige el modelo principal; el
  segundo hueco del AFE carga la otra palabra del paquete (Hi ESP). Ojo: si se deja el
  segundo hueco sin fijar, el AFE carga el mismo modelo dos veces y duplica la CPU.
- WakeNet sigue escuchando durante la ventana de orden (repetir la palabra reinicia la
  espera); durante la grabación y la subida a wit.ai no se le alimenta, así que la
  palabra dentro de la propia frase no reinicia el ciclo.
- En modo offline el VAD **no** dispara grabaciones por sí solo: hablar cerca de la
  placa sin decir la palabra no gasta peticiones a wit.ai.

Probado con voz sintética del PC (`tools/say.ps1`): «Jarvis» → «enciende la lámpara al
treinta por ciento» → `encender 30%`; «prende el led y bájalo a la mitad» →
`encender` + `brillo 50%`; «Hi ESP» → «ilumina el escritorio a tope» → `encender 100%`.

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
| «prende el bombillo **y** apaga el motor» | dos órdenes, cada una en el historial |
| «enciende la luz **y ponla** al 50» | la segunda hereda el dispositivo |
| «apaga la luz **y el motor**» | la segunda hereda el verbo |
| «**apágala**», «**enciéndeme** el led», «**súbelo** un poco» | pronombres pegados; «un poco» = ±10 |
| «**ilumina** / **alumbra** / **dale** a la sala», «**quita** / **mata** la luz» | vocabulario coloquial |
| «apaga **las luces**», «abre **las cortinas**» | grupo por tipo |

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
- v5: la web pide un PIN y usa sesiones (ver arriba). Aun así, no la expongas a
  internet abriendo puertos en el router: no lleva HTTPS.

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
| `[wake] no hay modelos en la particion "model"` | ejecuta `toolslash_models.ps1` una vez |
| No responde a «Jarvis» | pronúnciala como en inglés, a menos de ~2 m; sube la *Sensibilidad* en Ajustes. Mira que el LED esté azul (reposo): en ámbar falta WiFi/token, en naranja está ocupado con la orden anterior |
| Detecta «Jarvis» (cyan) pero luego «no dijiste la orden» | habla dentro de los 6 s; el serie muestra `nivel max` vs `umbral` para ver si llegó voz |
| Se activa sola | baja la *Sensibilidad* a normal o baja |
| Quiero «casita» | imposible offline (WakeNet no admite palabras propias): usa el modo **online** en Ajustes → Palabra de activación |
| Error al compilar `ledcSetup`… | estás en core 2.x; la v3 necesita 3.3.x. Otros sketches viejos (calculadora) necesitan `ledcAttachChannel`/`ledcWrite(pin,…)` en 3.x |
