# Continuar con las mejoras

Estado del proyecto a **30 de diciembre de 2026** y lo necesario para retomarlo: qué se hizo en las
rondas de interfaz (v3.3 / v4.1) y de temas, reposo y rutinas (v3.4 / v4.2), cómo se compila y se prueba, qué reglas hay que respetar y qué
queda pendiente, por prioridad.

---

## 1. Dónde está cada cosa

| Qué | En este repo | Carpeta de trabajo en el PC |
|---|---|---|
| **v4.2** (pantalla + LLM "Jarvis") | raíz del repo | `Documentos/Arduino/ESP32S3/AsistenteVozESP32S3_v4` |
| **v3.4** (pantalla, sin LLM) | `versiones-anteriores/v3` | `Documentos/Arduino/ESP32S3/AsistenteVozESP32S3_v3` |
| Librería **PantallaUI** | `libraries/PantallaUI` | `Documentos/Arduino/libraries/PantallaUI` |
| Render original (Calculadora_S3) | — | `Documentos/Arduino/CALCULADORA 74HC165/Calculadora_S3/src/hal/aa.*` |

**En la placa** (ESP32-S3 N16R8, ILI9341 2,8" táctil, puerto **COM5** con CH343) está cargada la
**v3.4**. La v4.2 compila, pero no se ha subido.

> En el repo, la v3 vive en una carpeta llamada `v3`. Arduino exige que la carpeta se llame como el
> `.ino`, así que para compilarla hay que copiarla a una carpeta `AsistenteVozESP32S3_v3`.

---

## 2. Compilar, subir y probar

```sh
# arduino-cli no está en el PATH: es el que trae el IDE
CLI="/c/Program Files/Arduino IDE/resources/app/lib/backend/resources/arduino-cli.exe"
FQBN="esp32:esp32:esp32s3:PSRAM=opi,CDCOnBoot=default,FlashSize=16M,PartitionScheme=app3M_fat9M_16MB"

"$CLI" compile -u -p COM5 --fqbn "$FQBN" .      # compilar y subir (core esp32 3.3.11)
```

- **Librerías**: ArduinoJson 7, Adafruit MQTT, Adafruit ILI9341 / GFX y **PantallaUI**. Copia
  `libraries/PantallaUI` a `Documentos/Arduino/libraries/` (o crea un enlace) antes de compilar.
- **Particiones**: v3 y v4 comparten las posiciones de `spiffs` (dispositivos) y `model` (WakeNet).
  Pasar de una a otra no borra nada. La partición `llm` de v4 es la `app1` de v3 (sin usar).
- **Tests de host** (PC, sin placa). El `run_tests.sh` pide `-fsanitize=undefined`, y el MinGW de este
  PC no trae `libubsan`, así que se compila a mano:

  ```sh
  # v3
  g++ -std=c++17 -O2 -Wall -Wextra -Werror -DHOST_TEST -o t.exe test/host/test_main.cpp \
      src/chat/Utf8Text.cpp src/chat/ChatLog.cpp src/ui/KeyboardLayout.cpp src/storage/PrefsData.cpp && ./t.exe
  # v4: añade test/host/test_q8_chat.cpp y src/llm/*.cpp, y ejecuta  ./t.exe test/host/fixtures
  # PantallaUI
  g++ -std=c++17 -Wall -Wextra -Werror -o p.exe libraries/PantallaUI/test/host/test_pui.cpp \
      libraries/PantallaUI/src/pui_*.cpp libraries/PantallaUI/src/gen/pui_*.cpp && ./p.exe
  ```

- **Ver la pantalla sin mirarla**: `tools/captura.py` vuelca el framebuffer por serie a PNG, y `/toque X Y`
  simula toques:

  ```sh
  export MSYS_NO_PATHCONV=1 PYTHONIOENCODING=utf-8   # Git Bash: si no, "/ir" llega como ruta de Windows
  python tools/captura.py COM5 equipos.png "/ir equipos" "/toque 300 55"
  ```

  Cada orden tiene una pausa de 0,6 s. Para esperas más largas (un escaneo WiFi), usa un script propio
  con `time.sleep`.

---

## 3. Qué se hizo en esta ronda

| Cambio | Archivos | Verificación |
|---|---|---|
| **PantallaUI**: texto DejaVu suavizado y proporcional (8 estilos), corrección gamma, 32 iconos en 24/16 px, formas suavizadas | `libraries/PantallaUI` | tests de host (198 comprobaciones), compilado, visto en la placa |
| Toda la interfaz pasa a PantallaUI (misma API de `draw::`, con sobrecargas para `pui::Estilo`) | `src/ui/Draw.*` | compilado v3/v4, capturas de todas las pestañas |
| Chat con letra proporcional: ajuste de línea por píxeles (`text::wrapPx`) | `src/chat/Utf8Text.*`, `ChatScreen.cpp` | tests de host + captura |
| Teclado: capa nueva **`#+=`** (`Action::MORE`, `Layer::EXTRA`); render común en `draw::keyboard` | `KeyboardLayout.*`, `Draw.cpp` | tests de host + captura |
| **Equipos** en tarjetas: toque = encender/apagar, `›` o mantener = detalle, deslizador en vivo, colores de 26 px | `DevicesScreen.cpp`, `Screens.h` | captura de la lista y del detalle |
| **Ajustes → Red WiFi** (`WifiScreen`): escaneo, contraseña oculta con ojo, "Otra red" | `WifiScreen.cpp`, `SettingsScreen.cpp`, `Ui.*` | en la placa: lista, teclado y fallo con una red inexistente |
| **WiFi sin bloquear**: `tryConnect()` bloqueante cambiado por una máquina de estados (`Paso`/`Origen`) | `net.cpp`, `net.h` | en la placa: la interfaz sigue viva mientras prueba |
| La red nueva **se prueba antes de guardarla**; si falla, la anterior sigue guardada | `net.cpp` | en la placa (red inexistente) |
| Tras una prueba fallida, reconexión inmediata a la red buena (antes no volvía nunca) | `net.cpp` | revisado en el código; no probado con una red real que falle |
| Estado y QR cortan el texto por píxeles | `StatusScreen.cpp`, `QrScreen.cpp` | captura de Estado |

### 3b. Segunda ronda: temas, reposo y rutinas (v3.4 / v4.2)

| Cambio | Archivos | Verificación |
|---|---|---|
| **Temas**: modo claro / oscuro / automático (oscuro de 19:00 a 07:00) y 6 colores principales. Los colores de `theme::` pasan a ser variables que rellena `theme::aplicar()`; los nombres no cambian | `src/display/Theme.*`, `Ui.cpp` (`temaAlDia`), `Draw.cpp` (`KNOB`) | tests de host (contraste de cabecera y botones en los 12 temas); capturas en oscuro y en morado |
| Guardado del tema en **claves NVS aparte** (`tema`, `acento`, `reposo`): el bloque `cfg` no cambia de tamaño, así que no se pierden las preferencias anteriores | `src/storage/Prefs.*` | en la placa: sobrevive al reinicio |
| **Reposo con reloj**: tras N minutos sin tocar (nunca, 30 s, 1, 2, 5 o 10 min), reloj de 72 px con barra de segundos, fecha en español y píldoras de WiFi, equipos y voz. Un toque vuelve; la voz o un mensaje tuyo despiertan en el chat; los avisos del sistema no | `ClockScreen.cpp`, `Ui.cpp` (`reposo`, `sleepNow`, `wake`), estilo `RELOJ` en PantallaUI | en la placa: reposo de 30 s y despertar |
| **Rutinas**: hasta 8, cada una con hasta 6 órdenes de `command_engine`. Se lanzan a su hora (días de la semana), con ▶ (Ajustes → Rutinas, o la fila de píldoras de Equipos) o diciendo su nombre («buenas noches», «activa la rutina …») | `src/rutinas/Rutina.*` (puro, con tests), `Rutinas.*` (`/rutinas.json`), `RoutinesScreen.cpp`, `Conversation.cpp`, `App.cpp` | tests de host; en la placa: creada desde la pantalla, lanzada por voz (serie) y recargada tras reiniciar |
| PantallaUI 1.1: estilo `RELOJ` (72 px, solo cifras) e iconos `PLAY`, `MAS`, `PAPELERA` | `libraries/PantallaUI` | tests de host (215 comprobaciones) |

En la placa quedó creada la rutina de ejemplo **«Buenas noches» → «apaga todo»** (sin hora).

**No verificado todavía**: una rutina **con hora** disparándose sola (el programador está probado
en el host, no esperando a la hora en la placa), y conectar con éxito a una red **nueva** desde la pantalla (hace falta una
red y su clave), el portal cautivo con la conexión por pasos, y la v4.1 en la placa.

### 3c. Tercera ronda: agregar y borrar equipos desde la pantalla (v3.5 / v4.3)

| Cambio | Archivos | Verificación |
|---|---|---|
| **Nuevo equipo** en tres pasos: tipo (LED, Bombillo, LED RGB, Tira RGB, Motor, Cortina), nombre con teclado (propone uno libre, p. ej. «Bombillo 2») y pines. Los pines salen de `gpio_map.h` (solo los asignables); los que usa otro equipo aparecen apagados con su nombre; los de cuidado (38–42) explican por qué. Interruptor «Relé activo en bajo» | `src/ui/NewDeviceScreen.cpp`, `src/equipos/Borrador.*` (puro, con tests), `Screens.h`, `Ui.*` (`ScreenId::NUEVO_EQUIPO`) | tests de host (37 comprobaciones); en la placa: creado «Bombillo 2» en el GPIO 47 y borrado |
| «Crear» arma el mismo JSON que `POST /api/devices` y llama a `Devices::create`: la validación (pin libre, repetido, canales PWM, nombre) es la misma que la de la web y su motivo se ve en un aviso. Los tipos que no caben en los 8 canales PWM salen apagados en el paso 1 | `NewDeviceScreen.cpp` | en la placa |
| Equipos: tarjeta **«Agregar equipo»** al final de la cuadrícula (mientras haya sitio, máx. 12) y botón **«Borrar»** en el detalle, que pide un segundo toque en 3 s | `DevicesScreen.cpp` | en la placa |

El tipo **Personalizado** (capacidades a mano) y **cambiar los pines** de un equipo ya creado siguen solo en la web.

---

## 4. Reglas para seguir trabajando

1. **v3 y v4 comparten archivos.** Estos son idénticos en las dos y se editan a la vez (o se copian):
   `net.*`, `src/ui/Draw.*`, `DevicesScreen.cpp`, `WifiScreen.cpp`, `KeyboardLayout.*`, `Utf8Text.*`,
   `Theme.*`, `Ui.h`, `Clock.*`, `ClockScreen.cpp`, `RoutinesScreen.cpp`, `NewDeviceScreen.cpp`,
   `src/rutinas/*`, `src/equipos/*`, `test/host/test_ui_v33.h`, `test_tema.h`, `test_rutinas.h`, `test_equipos.h`. Estos difieren por el LLM y se parchean en las dos:
   `ChatScreen.cpp`, `Screens.h`, `SettingsScreen.cpp`, `StatusScreen.cpp`, `Ui.cpp`, `Prefs.cpp`,
   `Conversation.cpp`, `App.cpp`.
2. **Nada de fuentes 6×8 ni de `fillCircle`/`fillRoundRect` nuevos en la interfaz**: usa `draw::` o
   `pui::`. El suavizado mezcla con lo que ya hay en el `Frame`, así que se dibuja de atrás adelante.
3. **Fuentes e iconos se generan**, no se editan: `libraries/PantallaUI/tools/gen_fuentes.py` (añade
   caracteres en `EXTRA`) y `gen_iconos.py` (dibuja con las primitivas y añade a `ICONOS`). Necesitan
   Pillow y matplotlib. `src/gen/` no se toca a mano.
4. **Nada que bloquee en `loop()`**: la pantalla, las órdenes de voz y la web comparten ese hilo.
   Esperas largas, por pasos o en una tarea.
5. **Credenciales**: la clave WiFi nunca se muestra ni se registra en el log. La escrita en pantalla
   se borra de la RAM (`WifiScreen::wipe`) al enviarla o al salir.
6. Sube `FW_VERSION` en `config.h` con cada cambio que se cargue en la placa.

---

## 5. Pendiente, por prioridad

| # | Qué | Por qué | Esfuerzo |
|---|---|---|---|
| P1 | **`CONNECT_TIMEOUT_MS` duplicado**: `Adafruit_MQTT.h` lo redefine a 6000 y `net.cpp` usa ese valor, no los 15 s de `config.h` | cada intento WiFi dura 6 s; con routers lentos puede fallar sin necesidad | bajo: renombrar a `WIFI_CONNECT_TIMEOUT_MS` |
| P1 | Probar en la placa el **cambio a una red real** desde Ajustes, y el **portal** | camino feliz y portal sin verificar en hardware | bajo |
| P2 | Rutinas: probar una **con hora** en la placa y mostrar en el reloj de reposo la próxima | el programador solo se ha probado en el host | bajo |
| P2 | Rutinas en la **web** (API `/api/rutinas`) | hoy solo se editan en la pantalla | medio |
| P2 | **Unificar v3 y v4** en un solo código con `#define CON_LLM 0/1` (o la interfaz como librería) | hoy cada cambio se hace dos veces; es fácil que diverjan | medio |
| P2 | `run_tests.sh`: usar `-fsanitize` solo si el compilador lo soporta | en este PC el script falla al enlazar | bajo |
| P2 | Equipos: **avisar si una orden falla** (`Devices::set*` devuelven `bool`) y estado "pendiente" | hoy un fallo no se ve en la tarjeta | bajo |
| P2 | **Medir el tiempo de fotograma** con PantallaUI (ms por render, `Frame::lastPixels`) | el suavizado lee y escribe PSRAM por píxel; no se ha medido | bajo |
| P2 | Equipos: **editar** uno ya creado desde la pantalla (nombre y pines, con `Devices::update`) y tipo Personalizado | hoy solo en la web | medio |
| P3 | Equipos **agrupados por habitación** | hace falta un campo `room` en `devices.json` y en la web | medio |
| P3 | Pasar a PantallaUI lo que queda con primitivas clásicas: pico de las burbujas, puntos de "escribiendo" (v4), pantalla de calibración, arranque (`display::text`) | coherencia visual | bajo |
| P3 | `Net::begin()` sigue esperando en el arranque (escaneo + hasta 3 intentos) | el arranque tarda con el router caído; mostrar el progreso en pantalla | bajo |
| P4 | Token de wit.ai desde la pantalla | se decidió dejarlo en la web (unos 32 caracteres en un táctil resistivo) | — |

---

## 6. Copias de seguridad

Antes de esta ronda se guardaron `AsistenteVozESP32S3_v3_backup_antes_ui_2026-12-30.zip` y
`AsistenteVozESP32S3_v4_backup_antes_ui_2026-12-30.zip` en `Documentos/Arduino/ESP32S3/`. Para volver
a la interfaz anterior en la placa, descomprime y sube con el mismo FQBN.
