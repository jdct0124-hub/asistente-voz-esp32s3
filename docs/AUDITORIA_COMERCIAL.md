# Auditoría para nivel comercial (E3) — Asistente de voz ESP32-S3

Fecha: 2026-12-30 · Código: v3.5.0 (sin LLM, en la placa) y v4.3.0 (con LLM), rama
`feat/pantallaui-equipos-wifi`, commit bce926d · Madurez exigida: **E3, producto que se vende**.

## 1. Resumen ejecutivo

**Veredicto: es un prototipo E1 muy bueno; no es apto para venderse.** La interfaz y la lógica pura
están a nivel de producto. La seguridad, la actualización en campo y el modelo de servicio no lo
están.

Los tres bloqueantes principales:

1. **Cualquiera en la red de la casa (o una página web que el usuario abra) controla el equipo**:
   la API web no tiene autenticación ni protección CSRF. Puede encender salidas, cambiar la WiFi,
   reiniciar, **grabar el micrófono y descargar el audio** (`/api/assistant/record` + `/audio.wav`).
2. **No se puede actualizar en campo**: hay particiones OTA, pero ningún código de OTA. Un fallo
   descubierto después de vender obliga a recoger las unidades.
3. **Los secretos viajan y se guardan sin protección**: la clave de Adafruit IO va en claro por MQTT
   en el puerto 1883; el token de wit.ai va por TLS **sin validar el certificado**; la clave WiFi y
   los tokens están en NVS sin cifrar.

Además, el **modelo de producto** depende de que cada comprador cree su cuenta de wit.ai y de
Adafruit IO y pegue los tokens. Eso no es un producto de consumo.

Recuento (hallazgos confirmados): **CRÍTICO 5 · ALTO 8 · MEDIO 7 · BAJO 3**, más 8 de calidad
estructural del código (sección 5).

---

## 2. Alcance y método

- Inventario y escáner automático de la skill (`inventory.py`, `embedded_lint.py --target esp32s3
  --maturity E3`) sobre v3 y v4 por separado. Cada candidato se confirmó leyendo el código.
- Revisión manual: arranque (`App.cpp`), red (`net.cpp`), API (`api.cpp`), voz (`voice.cpp`),
  dispositivos (`devices.cpp`), ajustes (`settings.cpp`), particiones y la interfaz (`src/ui`).
- Diferencias v3/v4 con `diff -rq`.
- **Límites:** sin esquemático ni foto del montaje, así que lo de hardware son hipótesis. No se
  revisaron línea a línea `web/index.html`, `wake.cpp`, `src/llm/*` ni `command_engine.cpp`. Las
  licencias y condiciones de wit.ai no se verificaron en esta sesión. La v4.3 no se compiló para la
  placa (el PC se quedó sin memoria); sus tests de host sí pasan.

---

## 3. Hallazgos de producto (embebido, seguridad, robustez)

### C1. API web sin autenticación y vulnerable a CSRF
- **Severidad: CRÍTICO.** Control total del equipo y escucha remota. Probabilidad alta en una red
  doméstica con invitados, IoT de terceros o cualquier web maliciosa.
- **Evidencia:** `api.cpp:270-288` registra 21 rutas sin comprobar nada. `readBody` lee
  `server.arg("plain")`, así que un `fetch` con `Content-Type: text/plain` desde otra web no
  necesita preflight CORS (CSRF directo a `http://vozagente.local/api/...`).
- **Impacto:** encender o apagar cargas, cambiar la red (y dejarlo en portal), reiniciar en bucle,
  `POST /api/assistant/record` y luego `GET /audio.wav` = grabar la casa.
- **Solución:**
  1. Emparejamiento: un PIN de 6 cifras que se muestra en la pantalla y da una cookie de sesión
     aleatoria (guardada en NVS y rotable desde Ajustes).
  2. Exigir la sesión en todo `/api/*` y en `/audio.wav`.
  3. Rechazar el `Origin`/`Host` ajenos y exigir `Content-Type: application/json` (fuerza el
     preflight).
  4. Quitar `/audio.wav` y `record` del firmware de producción, o dejarlos detrás de un «modo
     servicio».
- **Verificación:** un `curl` sin cookie devuelve 401; una página de prueba en otro origen no logra
  `POST`.
- **Prioridad: P1.**

### C2. Sin OTA
- **Severidad: CRÍTICO** para E3. Sin forma de corregir en campo.
- **Evidencia:** `partitions.csv` tiene `ota_0`/`ota_1`/`otadata`, pero no hay `Update.h`,
  `esp_ota_*` ni `ArduinoOTA` en todo el código.
- **Solución:**
  1. OTA por HTTPS desde tu servidor, con firmware firmado (Secure Boot v2, o al menos verificar la
     firma de la imagen).
  2. Marcar la imagen como válida solo tras arrancar bien (`esp_ota_mark_app_valid_cancel_rollback`
     después de pantalla, WiFi y voz OK), con rollback automático.
  3. Despliegue escalonado.
- **Verificación:** actualizar, cortar la corriente a mitad de escritura y comprobar que arranca la
  imagen anterior; una imagen que se cuelga al arrancar vuelve sola a la anterior.
- **Prioridad: P1.**

### C3. MQTT en claro con la clave de Adafruit IO
- **Severidad: CRÍTICO.** Credencial de cuenta expuesta en cada conexión, por internet.
- **Evidencia:** `config.h:48` `AIO_SERVERPORT 1883`; `net.cpp:43` `WiFiClient mqttClient` (sin
  TLS); `net.cpp:214` pasa `cfg.aioKey` como contraseña.
- **Solución:** puerto 8883 con `WiFiClientSecure` y la CA de io.adafruit.com. Para producto, un
  broker propio con un certificado por dispositivo (ver C5).
- **Prioridad: P1.**

### C4. TLS sin validar el certificado (wit.ai)
- **Severidad: CRÍTICO.** Quien controle la red (WiFi pública, router comprometido) se hace pasar
  por api.wit.ai, roba el token y recibe el audio.
- **Evidencia:** `voice.cpp:238` y `net.cpp:359`, `setInsecure()`.
- **Solución:** `setCACertBundle()` con el bundle de CAs del core, o `setCACert()` con la raíz de
  api.wit.ai. NTP ya existe; sin hora válida, no transmitir.
- **Verificación:** con un proxy MITM (mitmproxy) la conexión debe fallar.
- **Prioridad: P1.**

### C5. Modelo de servicio: cada cliente crea sus propias cuentas y tokens
- **Severidad: CRÍTICO para vender.** No es un fallo de código, es de arquitectura del producto.
- **Evidencia:** `App.cpp` avisa «Falta el token de wit.ai: configúralo en la web». El README pide
  crear la app de wit.ai y la cuenta de Adafruit IO.
- **Impacto:**
  - Un comprador normal no lo configura.
  - Si cada unidad lleva **tu** token, es una credencial compartida por toda la flota dentro del
    firmware, que cualquiera extrae del flash.
  - Dependes de un servicio gratuito de terceros sin acuerdo de servicio **[Supuesto: verificar
    las condiciones de uso comercial de wit.ai]**.
- **Solución:** un backend propio (tu servidor) que haga de intermediario con el reconocimiento de
  voz. Cada unidad lleva una identidad propia (certificado por dispositivo, provisionado en
  fábrica) y nunca un token de terceros. Alternativa sin nube: el reconocimiento de órdenes offline
  de ESP-SR (MultiNet), que el proyecto ya usa para la palabra «Jarvis» con WakeNet.
- **Prioridad: P1 (decisión de diseño).** Condiciona C3, C4 y la política de privacidad.

### A1. Secretos en NVS sin cifrar y sin cifrado de flash
- **Severidad: ALTO.** Requiere acceso físico, pero el equipo se vende y se revende.
- **Evidencia:** `settings.cpp:26-32` hace `putString("pass"| "wit" | "aiokey")` en claro. No hay
  Flash Encryption ni NVS encryption.
- **Solución:**
  - Flash Encryption en modo release y NVS cifrado (clave en eFuse).
  - Secure Boot v2.
  - Restablecimiento de fábrica que borre los secretos.
- **Prioridad: P2.** Se hace junto con la cadena de fabricación, porque quema eFuses y es
  irreversible.

### A2. El bucle principal no tiene watchdog
- **Severidad: ALTO.** Si `loop()` se cuelga (un `handleClient` que no vuelve, un bucle de red),
  el equipo queda congelado sin reiniciarse. Equipo que funciona sin supervisión.
- **Evidencia:** no hay `esp_task_wdt_add`/`enableLoopWDT` en el proyecto. El WDT por defecto vigila
  la tarea idle, no tu lógica **[Conocimiento: Arduino-ESP32 3.x no suscribe loopTask por
  defecto]**.
- **Solución:** suscribir `loopTask` y la tarea de voz al TWDT (8–10 s) y alimentarlo solo al final
  de una vuelta completa. En la tarea de voz, alimentarlo también durante la subida a wit.ai, que
  puede durar 15 s.
- **Verificación:** un `/colgar` de prueba (`while(1)`) debe reiniciar en menos de 10 s y registrar
  `TASK_WDT`.
- **Prioridad: P1** (esfuerzo bajo).

### A3. Sin persistencia de la causa de reinicio ni detección de bucle de reinicios
- **Severidad: ALTO.** Un brownout o panic repetido en campo es invisible y no tiene salida.
- **Evidencia:** `App.cpp:101-124` muestra la causa en pantalla, pero no la guarda. Hay partición
  `coredump`, pero nada la lee.
- **Solución:**
  - Contador de arranques en RTC/NVS: con 3 reinicios malos en menos de 2 min, arrancar en «modo
    seguro» (salidas apagadas, sin voz, solo web y pantalla).
  - Guardar las últimas 8 causas.
  - Exponer el coredump por la API de servicio.
- **Prioridad: P2.**

### A4. Al arrancar, las salidas recuperan el último estado y un relé activo en bajo da un pulso
- **Severidad: ALTO** si se controlan cargas de red (calefactor, bomba, enchufe). Tras un corte de
  luz todo vuelve a encenderse solo.
- **Evidencia:**
  - `devices.cpp` `load()` restaura `s["on"]` y llama `applyHardware`.
  - `attachHardware()` hace `pinMode(OUTPUT)` **antes** de escribir el nivel, y con `invert` el pin
    está un instante en bajo, es decir, relé activado.
- **Solución:**
  1. Una opción por equipo, «Al volver la luz: apagado (por defecto) / último estado».
  2. Escribir el nivel de reposo antes de `pinMode(OUTPUT)`.
  3. En hardware: pull-down o pull-up externo en cada salida, para el tiempo de arranque en que el
     pin está en alta impedancia **[Hipótesis: sin esquemático]**.
- **Verificación:** osciloscopio en la salida durante el arranque; no debe haber pulso de más de
  1 ms.
- **Prioridad: P1.**

### A5. Fragmentación del heap interno: el TLS puede dejar de funcionar a los días
- **Severidad: ALTO.** Estado: *sospecha*.
- **Evidencia:**
  - `voice.cpp:230` documenta que mbedTLS necesita unos 50 KB de RAM **interna contigua**.
  - `String` en cada orden (`App.cpp:179`, `voice.cpp:344`, `command_engine.cpp` con 25 usos,
    `api.cpp` con 16, `JsonDocument` dinámicos).
- **Impacto:** la voz deja de funcionar tras horas o días con HTTP -1, y solo se cura reiniciando.
- **Prueba que lo decide:** prueba de 72 h con una orden por minuto (`tools/say.ps1`), registrando
  `heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL)`. Si cae de forma sostenida, se confirma.
- **Solución:**
  - Reservar una vez (`String::reserve`) o pasar a `char[]` en las rutas que se repiten.
  - Hacer que mbedTLS asigne en PSRAM cuando sea posible.
  - Como último recurso, un reinicio programado de madrugada.
- **Prioridad: P2.**

### A6. El arreglo de un fallo se hizo en v4 y no llegó a v3, que es la que está en la placa
- **Severidad: ALTO.** El código ya divergió en errores reales (ver Q1).
- **Evidencia** (`diff` de `voice.cpp`), tres arreglos de v4 que v3 no tiene:
  1. `voice.cpp:189`: `millis() < protegidoHasta` falla al desbordar `millis()` (49,7 días). La v4
     ya usa la resta con signo.
  2. Un resultado tardío de la orden anterior se queda en la cola y marca la siguiente como OK o
     error (`xQueueReset` solo en v4).
  3. En modo «offline» sin modelo WakeNet, la v3 trata **cualquier frase** como una orden.
- **Solución:** pasar los tres arreglos a v3 ya (P1) y unificar el código (Q1).
- **Prioridad: P1.**

### A7. El portal WiFi abierto sin contraseña
- **Severidad: ALTO.** Mientras el equipo está en portal (primer uso o red caída), cualquiera cerca
  entra y lo configura. Sumado a C1, se apodera del equipo.
- **Evidencia:** `net.cpp:70` y `net.cpp:95`, `WiFi.softAP(AP_SSID)` sin contraseña.
- **Solución:** una contraseña por unidad impresa en la etiqueta o mostrada en la pantalla (WPA2),
  o provisión por BLE. Cerrar el portal tras 10 min sin uso.
- **Prioridad: P1.**

### A8. Carrera de datos sobre `cfg.witToken` (String) entre dos tareas
- **Severidad: ALTO** por la consecuencia (corrupción del heap), aunque la probabilidad es baja.
- **Evidencia:**
  - `voice.cpp:248` lee `cfg.witToken` desde la tarea de voz (núcleo 1).
  - `api.cpp:175` lo reasigna desde `loopTask`.
  - Un `String` reasignado mientras otro hilo lo copia puede leer memoria liberada.
- **Solución:** que la tarea de voz copie el token bajo un mutex a un `char[64]` propio, o que se
  lo pase un mensaje.
- **Prioridad: P2.**

### M1. Sin restablecimiento de fábrica
- **MEDIO.** No hay forma de devolver o revender el equipo limpio, ni de salir de una
  configuración rota sin un PC.
- **Solución:** mantener pulsado BOOT 10 s, o Ajustes → «Restablecer», con doble confirmación.
  Borra NVS (ajustes, WiFi y tokens), `devices.json`, `rutinas.json` y la calibración.

### M2. Tres formas distintas de guardar la configuración
- **MEDIO.** Hay `Settings` (`cfg`, de tipo `String`, espacio NVS «asistente»), `prefs::PrefsData`
  (un bloque binario) y las claves sueltas `tema`, `acento` y `reposo`, todo sin versión de esquema
  ni CRC.
- **Riesgo:** cada cambio de formato es una migración a mano.
- **Solución:** un módulo `config` con esquema versionado, valores por defecto y `sanitize`
  (`PrefsData` ya lo hace bien: generalizarlo).

### M3. El texto reconocido se escribe en el log serie
- **MEDIO** (privacidad). `voice.cpp:265` imprime cada frase dicha.
- **Solución:** niveles de log y, en producción, nivel WARN sin contenido de usuario.

### M4. `/audio.wav` se lee mientras la tarea de voz escribe el mismo búfer
- **MEDIO.** El audio sale mezclado. Desaparece si se aplica C1, que quita la ruta en producción.

### M5. `Net::begin()` bloquea el arranque
- **MEDIO.** Con el router caído, el arranque tarda decenas de segundos con la pantalla parada.
  Ya está en pendientes. Pasarlo a la máquina de estados no bloqueante que ya existe.

### M6. `CONNECT_TIMEOUT_MS` redefinido por `Adafruit_MQTT.h`
- **MEDIO.** Cada intento de WiFi dura 6 s y no 15. Renombrar a `WIFI_CONNECT_TIMEOUT_MS`.

### M7. Versiones de las librerías sin fijar y sin CI
- **MEDIO.** El build no es reproducible: el core 3.3.11 y las librerías se instalan a mano.
  `run_tests.sh` falla en este PC (`-fsanitize`).
- **Solución:** `arduino-cli` con un `sketch.yaml` que fije el core y las versiones de las
  librerías, o pasar a PlatformIO con `platformio.ini`. GitHub Actions que compile v3 y v4 y pase
  los tests de host en cada push.

### Bajos
- **B1.** `GPIO_TABLA` es `static` en un `.h`: hay una copia por cada archivo que lo incluye.
- **B2.** `draw::deviceIconId(uint8_t)` usa los números 0–5 en vez de `DevType`.
- **B3.** Los tests usan `strcpy` (`test_rutinas.h:24`, `:60`). Es inofensivo.

### Hardware y certificación (sin esquemático: lista de lo que falta)
Para vender hace falta:
- Una PCB propia, con un módulo **pre-certificado** como el ESP32-S3-WROOM-1, en lugar de la placa
  de desarrollo y cables **[Conocimiento]**.
- Una fuente especificada con margen para los picos de WiFi y relés, más una prueba de brownout.
- Supresión y aislamiento en las salidas de relé.
- Si conmuta tensión de red: distancias de aislamiento, fusible y caja ignífuga.
- Las certificaciones de radio y seguridad eléctrica del país de venta.
- El balance de corriente y el test de fábrica (sección 6).

Revisarlo con `pcb-design-pro` cuando exista el esquemático.

---

## 4. Funciona, pero...

- La voz depende de la nube. Sin internet solo queda la pantalla. Para un producto conviene que las
  órdenes básicas («enciende la luz») funcionen offline.
- Las rutinas con hora dependen de NTP. Sin hora no se disparan, y no se avisa.
- Las órdenes que publican por MQTT lo hacen desde cuatro sitios distintos, y con niveles
  distintos (Q3).

## 5. Calidad del código (revisión estructural)

Calibración: los archivos están sanos de tamaño (el mayor escrito a mano tiene 567 líneas;
`web_ui.h`, de 1146, es generado). La lógica pura tiene tests y se puede probar en el PC. Los
problemas son estructurales.

### Q1. Dos copias completas del proyecto (v3 y v4). Es el problema principal.
- 25 archivos difieren. Cada cambio se hace dos veces, con scripts de parche, y **ya hay arreglos
  que solo están en una** (A6).
- **Code judo:** un solo código con `#define CON_LLM 0/1` en `config.h`. Las diferencias reales son
  pocas y localizadas:
  - el gancho del LLM en `Conversation.cpp`;
  - los puntos de «escribiendo» en `ChatScreen`;
  - la sección del LLM en Ajustes y Estado;
  - la partición `model`.
- La v3 pasa a ser `CON_LLM=0` del mismo árbol, con un `sketch.yaml` por perfil. Desaparecen
  `versiones-anteriores/v3`, todos los scripts de parche y la regla «edita los dos».

### Q2. El campo de texto con teclado está copiado cuatro veces
- Chat, WiFi, Rutinas y Nuevo equipo repiten el mismo código:
  - `onDown` con el borrado y su repetición, más `onMove` y `onHold`;
  - `kb_.press` y la inserción con el límite de bytes;
  - el cursor que parpadea;
  - el recorte por la izquierda para que se vea el final del texto.
- **Code judo:** un componente `ui::CampoTexto` (con su `kb::Layout`, el búfer, la capacidad, la
  repetición y el parpadeo) con `down/move/hold/tap → {NADA, ENVIAR, OCULTAR}` y
  `render(f, placeholder, oculto)`. Cada pantalla pierde unas 50–70 líneas y las cuatro se
  comportan igual. La clave WiFi gana `wipe()` en un solo sitio.

### Q3. La publicación MQTT está repartida en cuatro sitios
- Las cuatro llamadas a `Net::mqttPublishDevice`:
  - `api.cpp:37`;
  - `Conversation.cpp:46`;
  - `Rutinas.cpp:58`, que además publica siempre nivel 100, aunque la orden fuera «al 50 %»;
  - `DevicesScreen.cpp:108`.
- Quien cambie un equipo y olvide publicar, deja a Adafruit IO desincronizado.
- **Code judo:** que `Devices::set*` notifique a un único observador (`Devices::onChange(cb)`), y
  que `Net` se suscriba una vez. Las cuatro llamadas desaparecen y el nivel publicado siempre es el
  real.

### Q4. El detalle de un equipo vive dentro de la pantalla de la lista, con `detail_ = -1`
- `DevicesScreen` tiene 507 líneas. Cada manejador (`onDown`, `onTap`, `render`, `canDrag`)
  empieza con `if (Device* d = detailDevice())`: dos pantallas en una con un modo nulo.
- **Code judo:** `DeviceScreen` como pantalla propia (`ScreenId::EQUIPO` con el id). La lista y el
  detalle quedan sin bifurcaciones, y Borrar, Atrás y el deslizador viven solo en el detalle.

### Q5. Cabecera y aviso flotante duplicados
- `renderHeader` existe en 5 pantallas con variaciones mínimas (atrás, subtítulo, «+», «paso»), y
  `toast` en 2.
- **Solución:** `draw::header(f, {titulo, sub, atras, accion})` y un `ui::Toast` común.

### Q6. `NewDeviceScreen` duplica la regla de canales PWM de `devices.cpp`
- `pwmDelTipo()` copia `pwmNeeded()`. Si cambia la regla, la pantalla miente.
- **Solución:** exponer `Devices::pwmNeeded(DevType, caps)` y `Devices::pwmFree()`. También se
  duplica la construcción de la lista de nombres (dos veces en el mismo archivo):
  `Devices::names(const char**)`.

### Q7. Dos estilos de código y dos capas mezcladas
- Los módulos de la raíz (`devices`, `net`, `api`, `voice`, `command_engine`) usan `String`,
  2 espacios y `Namespace::` en mayúscula.
- `src/` usa 4 espacios, `char[]`, `namespace` en minúscula y tests.
- **Solución:** mover los de la raíz a `src/` por dominio (`src/devices`, `src/net`, `src/web`,
  `src/voice`, `src/commands`), con `clang-format` común.

### Q8. Lo más importante no tiene tests
- `command_engine.cpp` (entender «pon la lámpara al 50 %»), `parseDevice` (la validación de pines y
  PWM) y la máquina de estados de `net.cpp` están acoplados a Arduino y no se prueban en el PC.
- **Solución:**
  - Separar la interpretación de órdenes como función pura (texto → intención), con una tabla de
    50–100 frases de prueba.
  - Separar `parseDevice` sobre una vista abstracta de los equipos.
  - Hoy los tests cubren solo los módulos puros y el umbral de un 80 % no se mide.

---

## 6. Lo que está bien (no romperlo al corregir)

- La interfaz:
  - framebuffer en PSRAM con envío solo de lo que cambió;
  - letra suavizada;
  - temas y reposo;
  - sin bloqueos en la conexión WiFi.
- Los modelos puros con tests de host: Rutina, Borrador, PrefsData, Theme, Utf8Text, teclado.
- La validación de GPIO centralizada en `gpio_map.h` y reutilizada por la web y la pantalla.
- Las escrituras atómicas (`.tmp` + `rename`) de `devices.json` y `rutinas.json`.
- La WiFi candidata se guarda solo si conecta.
- La clave WiFi tecleada se borra de la RAM.
- El token de wit.ai no se devuelve por la API (solo los 4 últimos caracteres).
- Entre tareas se comunica con colas, no con variables compartidas, salvo A8.
- Se registra la causa del reinicio en pantalla.
- Hay particiones OTA y de coredump ya previstas.

---

## 7. Plan para llegar a vendible

**Fase 1 — Seguridad básica y robustez, 1–2 semanas de firmware** (pasa de E1 a E2, se puede
instalar en casas de prueba):
1. A6: los tres arreglos de `voice.cpp` en v3.
2. A2: watchdog en `loopTask` y en la tarea de voz.
3. A4: «al volver la luz: apagado» y el orden nivel → `pinMode`.
4. C4: validar el certificado TLS.
5. C3: MQTT por TLS en el 8883.
6. C1: emparejamiento con PIN, sesión y bloqueo CSRF; quitar `record` y `/audio.wav`.
7. A7: portal con contraseña.
8. M1: restablecimiento de fábrica.
9. M6: el timeout de WiFi.

**Fase 2 — Mantenible y actualizable:**
1. Q1: un solo código con `CON_LLM`.
2. M7: versiones fijadas y CI.
3. C2: OTA firmada con rollback.
4. A3: modo seguro y causas de reinicio guardadas.
5. A5: la prueba de 72 h.
6. Q2–Q6.
7. Q8: tests de `command_engine`.

**Fase 3 — Producto (E3):**
1. C5: backend propio e identidad por dispositivo, o voz offline.
2. A1: Secure Boot y Flash Encryption.
3. PCB con módulo certificado, fuente y protecciones.
4. Certificación.
5. Test de fábrica: un modo que pruebe pantalla, táctil, micrófono y cada salida en menos de 30 s
   y lo registre por número de serie.
6. Número de serie y versión de hardware.
7. Política de privacidad (se envía voz a un tercero).
8. Manual del usuario.

---

## 8. Anexo: candidatos automáticos descartados

- `MEM-UNSAFE-STR` en `test/host/test_rutinas.h:24,60`: son tests de host con literales cortos.
  Queda como B3, sin riesgo.
- `TIME-WRAP-CMP` en `voice.cpp:189`: **confirmado en v3** (A6). En v4 ya está corregido.
- `WDT-ABSENT`: confirmado (A2).
- `MEM-STRING-LOOP` en `App.cpp:179` y `voice.cpp:344`: confirmado como uso de heap en código
  periódico. Su efecto real es una sospecha (A5) hasta hacer la prueba de 72 h.

---

## 9. Estado tras la v5 (2026-12-31)

Leyenda: ✅ hecho y probado · 🟡 hecho, falta probarlo en la placa o en campo · ⏳ pendiente (con motivo).

| # | Hallazgo | Estado | Dónde |
|---|---|---|---|
| Q1 | Dos copias del proyecto | ✅ un solo árbol con `CON_LLM` (`src/config/Perfil.h`, `LlmTaskStub.cpp`). Las preferencias y la NVS migran desde la v3 y la v4 | `PrefsData::migrate`, `partitions.csv` |
| C1 | Web sin autenticación, CSRF y escucha | ✅ PIN en pantalla + cookie `HttpOnly; SameSite=Strict` + JSON obligatorio + mismo origen. `record` y `/audio.wav` solo con `MODO_SERVICIO` | `src/web/Sesiones.*`, `api.cpp` |
| C2 | Sin OTA | ✅ (falta provocar la vuelta atrás con una imagen rota) `.avota` firmado con ECDSA P-256, desde la web o desde una URL HTTPS, con vuelta atrás (`verifyRollbackLater`) | `src/ota/*`, `tools/firmar_ota.py` |
| C3 | MQTT en claro | 🟡 TLS en el 8883 con el certificado comprobado. Sin cuenta de Adafruit no se puede probar aquí | `net.cpp` |
| C4 | `setInsecure()` | ✅ (probado con wit.ai) paquete de CAs del core, y sin hora (NTP) no se conecta | `src/net/Tls.*` |
| C5 | Cuentas por cliente | ⏳ decisión de producto: backend propio o MultiNet. Opciones y recomendación en `docs/PRODUCCION.md` §2 | — |
| A1 | Secretos sin cifrar | ⏳ procedimiento documentado. Quema eFuses: se hace en fabricación | `docs/PRODUCCION.md` §1 |
| A2 | Sin watchdog | ✅ de 20 s, en `loop()` y en la voz (fuera durante la subida, que ya tiene su timeout) | `App.cpp`, `voice.cpp` |
| A3 | Reinicios sin registro | ✅ las 8 últimas causas en NVS, y **modo seguro** tras 3 malos seguidos | `src/app/Historial.*` |
| A4 | Salidas tras un corte y pulso del relé | ✅ apagado por defecto, «restore» opcional por equipo, nivel de reposo antes de `pinMode` | `devices.cpp`, web |
| A5 | Fragmentación del heap | 🟡 mbedTLS pide sus búferes grandes a la PSRAM. **Falta la prueba de 72 h** (`tools/prueba_larga.py`) | `src/net/Tls.cpp` |
| A6 | Arreglos solo en la v4 | ✅ desaparece con Q1 | — |
| A7 | Portal abierto | ✅ WPA2 con clave propia de cada placa (en la pantalla), y cierre tras 10 min sin uso | `settings.cpp`, `net.cpp`, QR |
| A8 | Carrera en `cfg.witToken` | ✅ `Settings::Bloqueo`, copias para la voz, `ultimoOido` con cerrojo | `settings.*`, `voice.cpp` |
| M1 | Sin restablecer de fábrica | ✅ desde Ajustes (dos toques), la web, la serie y con BOOT 10 s | `src/app/Fabrica.*` |
| M2 | Tres almacenes sin versión | 🟡 `PrefsData` v2 con migración. `Settings` sigue con claves sueltas (ya versionables por clave) | `PrefsData.*` |
| M3 | Texto del usuario en el log | ✅ `LOG_TEXTO_USUARIO=0` | `voice.cpp` |
| M4 | Carrera en `/audio.wav` | ✅ la ruta no existe en producción | `api.cpp` |
| M5 | `Net::begin()` bloquea | ✅ arranque sin esperar | `net.cpp` |
| M6 | `CONNECT_TIMEOUT_MS` | ✅ `WIFI_CONNECT_TIMEOUT_MS` | `config.h` |
| M7 | Versiones y CI | 🟡 `sketch.yaml`, `tools/compilar.ps1` y GitHub Actions (tests + 2 perfiles). Falta ver la CI en verde en GitHub | `.github/workflows/ci.yml` |
| B1–B3 | Bajos | ✅ `inline` en `GPIO_TABLA`, `DevType` en los iconos, `snprintf` en los tests | — |
| Q2 | Teclado copiado 4 veces | ✅ los toques comunes en `kb::apoyar/deslizar/repetir/levantar`, con tests. El búfer sigue en cada pantalla, porque la WiFi tiene dos campos | `KeyboardLayout.*` |
| Q3 | MQTT en 4 sitios | ✅ `Devices::onChange`, nivel real, como mucho 1/s | `devices.cpp`, `net.cpp` |
| Q4 | Detalle dentro de la lista | ✅ `DeviceScreen` propia (`ScreenId::EQUIPO`) y `EquipoVista.h` común | `src/ui/DeviceScreen.cpp` |
| Q5 | Cabeceras y avisos duplicados | ✅ `draw::header` y `draw::Toast` | `Draw.*` |
| Q6 | PWM y nombres duplicados | ✅ `Devices::pwmNeeded`, `Devices::names` | `devices.*` |
| Q7 | Dos estilos | ⏳ `.clang-format` común. Mover `net`/`api`/`voice`... a `src/` queda para una ronda propia, porque toca todos los `#include` | `.clang-format` |
| Q8 | Motor sin tests | ✅ `test_comandos.cpp` prueba el motor real (40 frases). **Encontró y se corrigieron 3 errores**: cambiaba otro equipo si el nombrado no podía hacer la orden, «todas las luces» incluía motores y cortinas, y no entendía los colores en femenino | `test/host/` |
| F3 | Producto | 🟡 número de serie, versión de hardware, prueba de fábrica, borrador de privacidad y manual. ⏳ PCB y certificación | `docs/PRODUCCION.md`, `PRIVACIDAD.md`, `MANUAL.md` |

### Pruebas en la placa (2026-12-31, v5.0.0, perfil `voz`, COM5)

Compilado para el ESP32-S3 sin errores: 1,95 MB (62 % de app0) y 84 KB de RAM global.

| Prueba | Resultado |
|---|---|
| Arranque | Conserva los 3 equipos, la rutina, la WiFi y la calibración. Conecta sin bloquear el arranque. Serie `AV-BBDBD0` |
| A4 | Tras el reinicio, los 3 equipos arrancan **apagados** («0 de 3 activos») |
| C4 | `/wit`: «wit.ai responde correctamente (200 OK)», con el certificado comprobado y mbedTLS en PSRAM. Bloque interno mayor: 47–61 KB |
| C1 | Sin sesión, **401**. PIN malo, **401**. PIN bueno, cookie `HttpOnly; SameSite=Strict`. Otro `Origin`, **403**. `text/plain`, **415**. `/audio.wav`, **404** |
| C2 | Sin sesión, 401. Misma versión sin forzar, «no es más nueva». Paquete con **1 bit cambiado**, «FIRMA NO VALIDA» tras recibir 1,95 MB. Paquete bueno, se instala, arranca en **app1** «pendiente de validar» y queda **validado a los 60 s** |
| Q4/Q5 | La lista de equipos y el detalle (pantalla propia) se dibujan bien. El QR muestra el PIN |

**Hallazgo nuevo en la placa: NVS llena.** La NVS de 20 KB tenía 504 de 630 entradas ocupadas con datos de otros firmwares grabados antes en esta placa (`gps_cfg`, `familia`, `park`, `evq`...). Por eso no se guardaban ni las sesiones web ni el historial de reinicios.

- Ahora hay `/nvs` (diagnóstico) y `/nvs limpiar` (borra los espacios ajenos y conserva los del asistente y del WiFi). `/api/diag` muestra las entradas libres.
- Tras limpiar, con el visto bueno del usuario, quedan 405 libres, y la sesión y el historial sobreviven al reinicio.
- En una unidad nueva de fábrica esto no pasa: la NVS empieza vacía y el restablecimiento de fábrica la borra entera.

**No probado todavía:**

| Qué | Por qué |
|---|---|
| Watchdog con un cuelgue provocado | No hay una orden de cuelgue en el firmware de producción |
| Modo seguro en la placa | Probado solo en los tests del PC |
| Vuelta atrás tras una imagen que se cae | Hace falta compilar una imagen rota a propósito |
| MQTT TLS | Sin cuenta de Adafruit IO |
| Voz completa | Hace falta hablarle |
| `/fabrica` | Enciende 400 ms cada salida real |
| Perfil `llm` | Sin compilar para la placa |
| Prueba de 72 h | Hay que dejarla correr |
