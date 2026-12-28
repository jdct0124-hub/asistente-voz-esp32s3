# LLM Chat S3 — un LLM dentro del ESP32-S3

Un modelo **Llama-2 de 260 mil parámetros** (`stories260K`, de los
[tinyllamas de Karpathy](https://huggingface.co/karpathy/tinyllamas)) que corre
**en la propia placa**, sin WiFi ni PC, con un chat al estilo WhatsApp en la TFT
ILI9341 táctil. También se puede chatear desde el monitor serie: lo que
escribes allí aparece en la pantalla.

> **Qué esperar.** Es un modelo de *cuentos infantiles en inglés*: continúa el
> texto que le das. No sigue instrucciones, no responde preguntas y no sabe
> español. Funciona bien con comienzos como `Once upon a time`, `The cat`,
> `Lily and Tom went to`. Es lo más grande que entra con sentido en un
> microcontrolador; un modelo "de chat" de verdad necesita cientos de MB.

## Conexiones

Son las mismas que en `../ld2450_radar_screen` (`CONEXIONES_S3.md`): el radar
no se usa, así que GPIO17/18 quedan libres.

| Señal | GPIO |
|---|---|
| SPI SCK / MOSI / MISO (TFT + táctil + SD) | 12 / 11 / 13 |
| TFT CS / DC / RST | 10 / 14 / 9 |
| Táctil T_CS | 15 (T_IRQ en el 16, cableado pero no se lee) |
| microSD CS | 21 (sin uso, se fija en alto) |
| LED de la TFT | 3V3 |

Si ya calibraste el táctil con el firmware del radar, la calibración se
reutiliza: la NVS sobrevive a grabar otro sketch.

## Compilar y grabar

Placa **ESP32S3 Dev Module**:

| Opción | Valor |
|---|---|
| PSRAM | **OPI PSRAM** |
| Flash Size | 16MB (128Mb) |
| Partition Scheme | 16M Flash (3MB APP/9.9MB FATFS) |

```sh
arduino-cli compile --fqbn esp32:esp32:esp32s3:PSRAM=opi,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB .
arduino-cli upload  -p COM16 --fqbn esp32:esp32:esp32s3:PSRAM=opi,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB .
```

Librerías: Adafruit GFX y Adafruit ILI9341 (las mismas del radar). El modelo
va dentro del binario (`src/llm/ModelData.cpp`, 1 MB), no hace falta subir
ningún fichero aparte.

## Uso

**Pantalla**

- Toca la barra **Mensaje** y se abre el teclado. `^` pone la mayúscula (dos
  toques = bloqueo), `123` cambia a números, tildes, `¿` y `¡`, `⌫` borra
  (mantenlo para borrar seguido), `v` oculta el teclado y `>` envía.
- Mientras el modelo escribe, la cabecera dice *escribiendo...* y el botón
  verde se convierte en **■** (parar).
- Arrastra el dedo por el chat para ver mensajes anteriores. El botón redondo
  con la flecha vuelve al final.
- El engranaje abre **Ajustes**: temperatura, top-p, tokens máximos, mostrar la
  velocidad, mayúscula automática, copiar el chat por serie, la hora de los
  mensajes, borrar el chat, calibrar el táctil, valores por defecto y datos
  del sistema. Se guardan en NVS al salir.

**Monitor serie** (115200, final de línea *Nueva línea*)

Cualquier línea es un mensaje: sale en la pantalla con la marca `PC` y la
respuesta llega por la pantalla y por serie. Órdenes:

| Orden | Efecto |
|---|---|
| `/ayuda` | lista de órdenes |
| `/parar` | corta la respuesta |
| `/borrar` | borra el chat |
| `/temp 0.8` · `/topp 0.9` · `/tokens 160` | parámetros de muestreo (se guardan) |
| `/hora 14:30` | pone el reloj (la placa no tiene RTC: empieza en 00:00) |
| `/estado` | modelo, memoria, velocidad |
| `/ajustes` · `/chat` · `/calibrar` | cambia de pantalla |

## Cómo funciona

```
 ┌──────────── core 1 (loopTask) ─────────────┐   ┌──────── core 0 ────────┐
 │ SerialConsole ─┐                           │   │ LlmTask (prio 2)       │
 │ Táctil → Ui ───┼─> Conversation ─request──>┼──>│  Generator → Model     │
 │  Chat/Ajustes  │      ChatLog <──trozos────┼───┤  (llama2.c portado)    │
 │  → Frame (PSRAM, envío por diferencias)    │   │  pesos y caché KV en   │
 └────────────────────────────────────────────┘   │  PSRAM, ESP-DSP (SIMD) │
                                                  └────────────────────────┘
```

| Módulo | Qué hace |
|---|---|
| `llm/Llama` | Transformer, tokenizador BPE y muestreo de `llama2.c` (MIT), en C++ puro. Se prueba en el PC contra el `run.c` original |
| `llm/LlmTask` | Copia los pesos de flash a PSRAM (alineados a 16 B), comprueba ESP-DSP contra la versión C y genera en su tarea |
| `chat/ChatLog` | Historial (32 mensajes en anillo). Solo lo toca la UI |
| `chat/Conversation` | Une historial, modelo y serie |
| `chat/Utf8Text` | UTF-8 → glifos CP437 de la fuente de Adafruit (tildes, ñ, ¿, ¡) y ajuste de línea |
| `ui/KeyboardLayout` | Geometría y lógica del teclado (puro, probado en el PC) |
| `ui/ChatScreen`, `SettingsScreen`, `CalibScreen` | Pantallas |
| `display/Frame` | Framebuffer de 320×240 en PSRAM; solo envía las zonas que cambian |

Cada mensaje es un prompt independiente (el modelo no recuerda los turnos
anteriores; con 512 tokens de contexto y siendo un modelo de cuentos, no
aporta). Respuesta = continuación del texto hasta `max tokens` o hasta que el
modelo termina la historia.

## Pruebas en el PC

```sh
sh test/host/run_tests.sh
```

155 comprobaciones: UTF-8 y ajuste de línea, historial, teclado (capas,
mayúsculas, detección de teclas), ajustes, y el LLM comparado **carácter a
carácter** con la salida de `run.c` de llama2.c para el mismo modelo (voraz,
con semilla y temperatura 0.8, prompt vacío y prompt con tildes).

## Cambiar de modelo

Cualquier checkpoint `.bin` de llama2.c que quepa en flash (≤ 2,5 MB con el
esquema de particiones de arriba) y su tokenizador:

```sh
python tools/bin2cpp.py models/<modelo>.bin models/<tokenizador>.bin
```

`stories15M` (60 MB en float32) no cabe.
