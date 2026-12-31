# Continuar con las mejoras

> Resumen de la última sesión: [`SESION_2026-12-31.md`](SESION_2026-12-31.md).

Estado del proyecto a **31 de diciembre de 2026** y lo necesario para retomarlo. Desde la **v5** hay
**un solo código** para los dos perfiles: con LLM (Jarvis) y sin él. Las carpetas v3 y v4 quedan
congeladas como historia.

---

## 1. Dónde está cada cosa

| Qué | En este repo | Carpeta de trabajo en el PC |
|---|---|---|
| **v5** (los dos perfiles, `CON_LLM`) | raíz del repo | `Documentos/Arduino/ESP32S3/AsistenteVozESP32S3_v5` |
| v3.5 y v4.3 (congeladas) | `versiones-anteriores/v3`, historial de git | `..._v3`, `..._v4` |
| Librería **PantallaUI** | `libraries/PantallaUI` | `Documentos/Arduino/libraries/PantallaUI` |
| Clave privada de la OTA | **nunca** | `%USERPROFILE%\.asistente-ota\clave_privada.pem` |

**En la placa** (ESP32-S3 N16R8, ILI9341 2,8" táctil, **COM5**) está la **v5.0.0, perfil `voz`**, grabada y probada el 2026-12-31 (ver la sección 9 de `AUDITORIA_COMERCIAL.md`). Su NVS se limpió de datos de otros firmwares con `/nvs limpiar`.

---

## 2. Compilar, subir y probar

```powershell
tools\compilar.ps1 -Perfil voz -Puerto COM5       # sin LLM; -Perfil llm con Jarvis
tools\compilar.ps1 -Perfil voz -Firmar            # además, el paquete OTA .avota
tools\compilar.ps1 -Perfil voz -Servicio          # con /audio.wav (solo en el banco)
```

- `--jobs 1` siempre: este PC tiene poca RAM libre y Windows mata las compilaciones en paralelo.
- Las versiones exactas del core y de las librerías están en `sketch.yaml`. La CI
  (`.github/workflows/ci.yml`) compila los dos perfiles y pasa los tests en cada push.
- **Tests de host:** `sh test/host/run_tests.sh` compila dos veces (`CON_LLM=1` y `0`). Usa UBSan si
  el compilador lo trae. Cubre:
  - los modelos puros;
  - las sesiones de la web;
  - el historial de reinicios;
  - los paquetes OTA;
  - **el motor de órdenes real** (`test_comandos.cpp`, con `test/host/shim`).
- **Ver la pantalla sin mirarla**: `tools/captura.py` vuelca el framebuffer por serie a PNG, y
  `/toque X Y` simula toques (Git Bash: `export MSYS_NO_PATHCONV=1 PYTHONIOENCODING=utf-8`, y la ruta
  del PNG en formato Windows).
- **Consola serie**:
  - `/diag`: serie, reinicios y memoria;
  - `/wit`: prueba TLS;
  - `/fabrica`: prueba de fábrica;
  - `/restablecer BORRAR`.
- **Prueba larga (A5):** `python tools/prueba_larga.py COM5 --horas 72`.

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

### 3d. v5: un solo código y paso a producto

Todo lo de las fases 1 y 2 de `docs/AUDITORIA_COMERCIAL.md`. El estado de cada punto está en su
sección 9.

---

## 4. Reglas para seguir trabajando

1. **Un solo código.** Lo que solo existe con el LLM va detrás de `CON_LLM` (`src/config/Perfil.h`).
   Sin LLM, `llmTask` es `LlmTaskStub.cpp` y `Conversation` manda todo a las reglas. No vuelvas a
   copiar carpetas.
2. **Nada de fuentes 6×8 ni de `fillCircle`/`fillRoundRect` nuevos en la interfaz**: usa `draw::` o
   `pui::`. Cabecera: `draw::header`. Avisos: `draw::Toast`.
3. **Fuentes e iconos se generan**, no se editan (`libraries/PantallaUI/tools`).
4. **Nada que bloquee en `loop()` más de unos segundos.** Hay un watchdog de 20 s
   (`WDT_TIMEOUT_MS`). Una espera larga va por pasos o en su tarea; si no hay más remedio, llama a
   `esp_task_wdt_reset()`.
5. **Credenciales:**
   - la clave WiFi nunca se muestra ni va al log;
   - quien escriba en `cfg.witToken` o en `cfg.wakeMode` lo hace con un `Settings::Bloqueo`;
   - la tarea de voz lee con `Settings::copiarToken` y `Settings::modoVoz`.
6. **Estado de los equipos:** solo por `Devices::set*`. Ellos avisan a MQTT (`Devices::onChange`).
   No llames a MQTT a mano.
7. **Web:** las rutas nuevas van con `protegido(...)` en `api.cpp`. Las de banco, detrás de
   `MODO_SERVICIO`.
8. **TLS:** cada cliente seguro pasa por `tls::configurar()`. Nunca `setInsecure()`.
9. Sube `FW_VERSION` en `config.h` con cada cambio que se cargue en la placa. La OTA rechaza las
   versiones iguales o más viejas salvo que se fuerce.

---

## 5. Pendiente, por prioridad

| # | Qué | Por qué | Esfuerzo |
|---|---|---|---|
| P1 | **Decidir C5**: backend propio o voz sin internet (MultiNet) | sin eso cada cliente necesita cuentas de wit.ai y Adafruit | alto (decisión de producto) |
| P1 | **Prueba de 72 h** con `tools/prueba_larga.py` | confirma o descarta A5 (fragmentación) | bajo (esperar) |
| P1 | Perfil `llm`: compilar y probar en la placa (regrabar el modelo, la partición `llm` se movió) | este PC se queda sin RAM al compilarlo | medio |
| P2 | **Secure Boot + Flash Encryption** (`docs/PRODUCCION.md`) | quema eFuses: en fabricación | alto |
| P2 | Q2: componente `CampoTexto` para los 4 teclados (Chat, WiFi, Rutinas, Nuevo equipo) | duplicado; la clave WiFi tendría `wipe()` en un solo sitio | medio |
| P2 | Q7: mover los módulos de la raíz (`net`, `api`, `voice`...) a `src/` y un `clang-format` común | dos estilos en el mismo proyecto | medio |
| P2 | Rutinas en la web (`/api/rutinas`); editar un equipo desde la pantalla | hoy no se puede | medio |
| P3 | Equipos agrupados por habitación | campo `room` | medio |

---

## 6. Copias de seguridad

Antes de esta ronda se guardaron `AsistenteVozESP32S3_v3_backup_antes_ui_2026-12-30.zip` y
`AsistenteVozESP32S3_v4_backup_antes_ui_2026-12-30.zip` en `Documentos/Arduino/ESP32S3/`. Para volver
a la interfaz anterior en la placa, descomprime y sube con el mismo FQBN.
