# Asistente de Voz ESP32-S3 (wake word + voz a texto gratis + MQTT)

Convierte tu **ESP32-S3 + micrófono INMP441** en un asistente de voz:

1. **Reposo** — escucha el micrófono localmente. No usa internet: el umbral se
   calcula solo a partir del **ruido de fondo** medido al arrancar, y el audio sin
   voz sostenida (un portazo, una silla) se descarta en la placa sin subirlo.
2. **Grabación** — al oír voz graba la frase entera (arrancando 350 ms *antes* del
   disparo) y corta sola en cuanto te callas.
3. **Voz a texto** — sube el audio a **wit.ai** en **una sola petición** y busca en el
   texto la palabra de activación (por defecto `computadora`); lo que va después es la orden.
4. **Control** — muestra el texto por el monitor serie, lo señaliza con el **LED RGB**
   y publica el comando en **Adafruit IO (MQTT)** para controlar un bombillo con
   **brillo de 0 a 100 %**.

> Di la wake word y la orden **seguidas** («casita, pon el brillo a 50»): así todo el
> ciclo son ~3-4 s. Decir solo la wake word y esperar también funciona, pero tarda el
> doble porque son dos viajes a wit.ai.

Todo el reconocimiento de voz es **gratis** (wit.ai de Meta) y el broker MQTT también
(Adafruit IO capa gratuita).

---

## 1. Materiales

| Componente        | Notas                                                        |
|-------------------|--------------------------------------------------------------|
| ESP32-S3          | Con **PSRAM** recomendado (el buffer de 3 s son ~96 KB).     |
| Micrófono INMP441 | Micrófono digital I2S.                                        |
| Cables dupont     | 6 conexiones.                                                |
| WiFi 2.4 GHz      | El ESP32 no usa 5 GHz.                                        |

---

## 2. Cableado INMP441 → ESP32-S3

| INMP441 | ESP32-S3        | Constante en el `.ino` |
|---------|-----------------|------------------------|
| VDD     | 3V3             | —                      |
| GND     | GND             | —                      |
| SD      | GPIO 4          | `I2S_DIN`              |
| SCK     | GPIO 5          | `I2S_BCLK`             |
| WS      | GPIO 6          | `I2S_WS`               |
| L/R     | GND             | (canal izquierdo)      |

> Puedes cambiar los pines en la sección **CONFIGURACION** del `.ino`. Evita los pines
> de arranque (0, 3, 45, 46) y los del flash/PSRAM interno.

---

## 3. Cuentas gratuitas necesarias

### 3.1 wit.ai (voz a texto, gratis, sin tarjeta)
1. Entra a <https://wit.ai> y pulsa **Continue with Facebook** (es de Meta; sirve
   cualquier cuenta de Facebook, no piden tarjeta).
2. **New App** → ponle un nombre (ej. `asistente-casa`) → en **Language** elige
   **Spanish** → *Create*.
3. Dentro de la app, menú izquierdo abajo → **Management ▸ Settings** (o el engranaje ⚙️).
4. En **API Details** copia el **Server Access Token**: son ~32 caracteres en
   mayúsculas, tipo `XJ4K2...`. Es el que empieza por *Server*, **no** el
   *Client Access Token*.
5. Pégalo en el **portal web** de la placa (campo *Server Access Token*), no en el código.

> No necesitas entrenar intents ni utterances: usamos solo el endpoint `/speech`
> (voz → texto), que ya funciona con la app recién creada.

**Comprobar que el token sirve** (desde el PC, con un `.wav` cualquiera):

```bash
curl -X POST 'https://api.wit.ai/speech?v=20240401' \
  -H "Authorization: Bearer TU_TOKEN" \
  -H "Content-Type: audio/wav" --data-binary @prueba.wav
```

Si responde `401` el token está mal copiado; si responde un JSON con `"text"`, está listo.

### 3.2 Adafruit IO (MQTT, gratis)
1. Entra a <https://io.adafruit.com> y crea una cuenta.
2. Arriba a la derecha → **My Key** → copia **Username** y **Active Key**.
3. Pégalos en el **portal web** de la placa (campos *Usuario* y *Active Key*).
4. Crea dos *feeds* (Feeds → New Feed):
   - **brillo** — recibirá el valor 0–100.
   - **luz** — recibirá `ON` / `OFF`.
5. (Opcional) Crea un **Dashboard** con un *slider* ligado a `brillo` y un *toggle* a `luz`
   para ver/mandar valores desde el celular o la web.

---

## 4. Configuración por portal web (¡no se edita el código!)

Toda la configuración (WiFi, wit.ai, Adafruit IO, wake word) se hace desde una
**página web que hospeda la propia placa**. No hay que tocar el `.ino`.

**Cuándo se abre el portal:**
- En el primer arranque (aún no hay red guardada).
- Cuando no logra conectarse a la red guardada (p. ej. cambiaste de red o de clave).

> Una vez **conectado**, la misma página sigue disponible en la **IP que la placa
> toma en tu red** (la verás en el Monitor Serie como `Config web disponible en http://...`).
> Entra a esa IP desde tu celular/PC para reconfigurar sin reprogramar.

**Pasos:**
1. Al abrir el portal, la placa crea un WiFi llamado **`Asistente-Voz`** (abierto).
2. Conecta tu celular o PC a ese WiFi. Suele abrirse sola la página; si no,
   entra a **http://192.168.4.1**.
3. Pulsa **Buscar redes**, elige tu WiFi y escribe la contraseña.
4. Pega el **token de wit.ai**, tu **usuario y key de Adafruit IO**, y ajusta la
   **palabra de activación** (por defecto `computadora`).
5. **Guardar y conectar** → la placa **prueba la red sin apagar el punto de acceso**
   y la propia página te dice el resultado: si conectó, te muestra la IP; si falló,
   te dice el motivo exacto (clave incorrecta, red no encontrada, señal débil…).
   Solo se reinicia cuando la conexión funcionó.
   (Los campos de secretos se pueden dejar vacíos para conservar el valor anterior.)

> Si el portal se vuelve a abrir tras un fallo, arriba del formulario aparece un
> aviso rojo con **el motivo del último intento**. Ese mensaje también sale por el
> Monitor Serie.

### 4.1 Entrar por nombre en lugar de por IP

Ya conectada, la placa se anuncia en tu red por **mDNS/Bonjour** con el nombre
`vozagente`, así que puedes abrir la misma página en:

```
http://vozagente.local
```

Funciona directo en **macOS** (Bonjour), Windows 10/11 y Linux con Avahi; en Android
puede que necesites usar la IP. El nombre se cambia en la constante `HOSTNAME` del `.ino`.

> Un dominio tipo `http://vozagente.com` **no es posible** sin comprar ese dominio
> y montar un DNS: `.com` lo resuelve internet, no tu router. Las dos alternativas
> reales son `vozagente.local` (arriba) o añadir a mano `192.168.0.107  vozagente.com`
> en el archivo `/etc/hosts` del Mac. Dentro del portal cautivo (WiFi `Asistente-Voz`)
> sí funciona **cualquier** nombre, porque la placa responde a todo el DNS.

Los ajustes finos de audio (ganancia, sensibilidad, duración) sí están en el `.ino`,
en la sección `1. CONSTANTES DE HARDWARE / AUDIO`:

| Constante        | Para qué sirve                                                      |
|------------------|---------------------------------------------------------------------|
| `MIC_GAIN`          | Sube si el micrófono se oye bajo; baja si satura.                |
| `VAD_FACTOR`        | Sensibilidad: cuántas veces el ruido de fondo hay que superar para grabar. Súbelo si se activa solo. |
| `VAD_MIN_THRESHOLD` | Suelo absoluto del umbral, para cuartos muy silenciosos.         |
| `MIN_VOZ_MS`        | Voz real mínima en la grabación para subirla a wit.ai (filtra portazos). |
| `PREROLL_MS`        | Audio que se guarda **antes** del disparo, para no cortar la primera sílaba. |
| `SILENCE_STOP_MS`   | Silencio seguido que cierra la grabación (700 ms).               |
| `MAX_UTTERANCE_S`   | Tope de grabación de una frase (5 s).                            |
| `LISTEN_TIMEOUT_MS` | Cuánto espera la orden tras oír la wake word sola.               |
| `RGB_LED_PIN`       | LED RGB integrado (48 en la mayoría de S3; algunas placas usan 38, −1 lo desactiva). |

---

## 5. Instalación en Arduino IDE

1. **Placa ESP32:** `Archivo → Preferencias → URLs adicionales`:
   `https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json`
   Luego `Herramientas → Placa → Gestor de tarjetas` → instala **esp32 by Espressif**
   (funciona con **v2.0.17** y también con v3.x; usa el driver I2S clásico incluido en el core).
2. **Librería MQTT:** `Programa → Incluir librería → Gestionar bibliotecas` →
   instala **Adafruit MQTT Library** (y **Adafruit BusIO** si lo pide).
3. **Selecciona la placa:** `Herramientas → Placa → ESP32 Arduino → ESP32S3 Dev Module`.
4. **Opciones recomendadas** en el menú *Herramientas*:
   - **PSRAM:** `OPI PSRAM` (o `Enabled`, según tu módulo).
   - **USB CDC On Boot:** `Disabled` — en esta placa el monitor serie sale por el
     puente UART (COM16). Si lo pones en `Enabled`, el `Serial` se va al USB nativo
     del S3 (otro puerto) y no verás nada en COM16.
   - **Upload Speed:** `921600`.
   - **Puerto:** `COM16`.

> ⚠️ Tienes **dos placas** conectadas: COM16 es este asistente y COM15 es otra placa
> (una "Calculadora Científica"). Asegúrate de seleccionar **COM16**.

---

## 6. Subir y probar

1. Conecta la placa (COM16) y pulsa **Subir** (→).
2. Abre el **Monitor Serie** a **115200 baudios**.
3. La **primera vez** verás `>>> PORTAL DE CONFIGURACION <<<`. Sigue la
   [sección 4](#4-configuración-por-portal-web-no-se-edita-el-código) para configurar
   por la web. Tras guardar, se reinicia y deberías ver:
   `WiFi OK` → `Conectando MQTT ... OK` → `Listo. Di "computadora"...`.
4. Ya configurado, di **la palabra de activación y la orden seguidas, en una sola frase**:
   - «**casita, pon el brillo a cincuenta**» ← forma recomendada, la más rápida.
   - «**casita, enciende la luz**»

   También puedes decir solo «**casita**»: el LED se pone **cyan**, verás
   `[ESCUCHANDO] dime que quieres` y tienes 6 s para dictar la orden. Es más cómodo
   pero tarda el doble, porque son dos viajes a wit.ai en vez de uno.

### Comprobar que el micrófono funciona

Tres formas, de la más rápida a la más concluyente:

**1. Vúmetro en la web** — abre `http://vozagente.local`, bloque *Micrófono*. La barra
sube al hablar y la marca roja es el umbral que dispara la grabación. Si al hablar
normal la barra no llega a la marca, el micro está lejos o falta ganancia.

**2. Test por el monitor serie** — escribe `m` + Enter. Durante 15 s dibuja el nivel
y al final da un veredicto:

```
=== TEST DE MICROFONO ===
  1247 |########                                | <-- dispara
--- RESULTADO ---
Pico crudo del I2S: 1100   |   Pico filtrado: 1247   |   Umbral: 400
MICROFONO OK: el nivel supera el umbral de disparo.
```

- `Pico crudo del I2S: 0` → **no llega nada**: es cableado. Revisa SD→4, SCK→5, WS→6, VDD→3V3, GND→GND.
- Llega pero flojo → casi siempre es **L/R sin conectar a GND**, o estás lejos del micro.

(`c` + Enter recalibra el ruido de fondo sin reiniciar.)

**3. Escuchar lo que oye la placa** — es la prueba definitiva. En la web, botón
**🎤 Grabar 5 s y escuchar**: graba y te deja reproducir el audio ahí mismo. La
grabación queda protegida 30 s para que ningún ruido la sobrescriba antes de oírla.

También puedes bajarla directamente:

```bash
curl -o prueba.wav http://vozagente.local/audio.wav
```

Es un WAV normal (16 kHz, 16 bits, mono) con **lo último que se grabó**, sea del botón
o de una activación por voz. Si en ese audio no se te entiende a ti, tampoco lo va a
entender wit.ai: acerca el micrófono o sube `MIC_GAIN`.

**Ajustar el nivel:** tras cada grabación, el serie y la web muestran el pico:

```
[NIVEL] pico 10729 de 32767  (nivel bueno)
```

Lo ideal está entre **3000 y 30000**. Por debajo, sube `MIC_GAIN` (4 → 8 → 16);
si pasa de 30000 satura y hay que bajarlo.

### Qué está haciendo la placa (LED RGB y monitor serie)

El LED integrado indica el estado en tiempo real, sin necesidad del PC:

| Color LED    | Estado      | Significado                                      |
|--------------|-------------|--------------------------------------------------|
| 🔵 azul tenue | `reposo`    | Escuchando el micrófono, esperando que hables.   |
| 🟢 verde      | `grabando`  | Está grabando tu frase. **Habla ahora.**         |
| 🔵 cyan       | `escuchando`| Oyó la wake word y espera la orden.              |
| 🟠 naranja    | `pensando`  | Subiendo el audio a wit.ai.                      |
| 🟣 morado     | `listo`     | Comando reconocido y publicado por MQTT.         |
| 🔴 rojo       | `error`     | No entendió el audio o la orden.                 |

En el monitor serie sale el ciclo completo con tiempos:

```
[GRABANDO] te escucho...
[PENSANDO] enviando a wit.ai...
   (2.4 s de audio -> wit.ai en 780 ms)
[OI] "casita pon el brillo a cincuenta"
** "casita" DETECTADA **
[COMANDO] "pon el brillo a cincuenta"
   >> brillo = 50%
[LISTO] ciclo completo en 3.4 s
```

Lo mismo se ve **desde el navegador**, en el bloque *En vivo* de `http://vozagente.local`:
estado, último texto oído y última acción. Ojo: mientras graba y sube el audio la placa
no atiende la web, así que el panel se congela ~3 s y salta directo al resultado; el LED
sí es instantáneo.

### Ejemplos de comandos que entiende

| Dices…                                  | Acción                          |
|-----------------------------------------|---------------------------------|
| «pon el brillo a 75» / «setenta y cinco»| `brillo=75`, `luz=ON`           |
| «enciende» / «prende la luz» / «máximo» | `brillo=100`, `luz=ON`          |
| «apaga» / «apagar la luz»               | `brillo=0`, `luz=OFF`           |
| «ponlo a la mitad» / «medio»            | `brillo=50`, `luz=ON`           |
| «mínimo»                                | `brillo=0`                      |

El texto reconocido siempre se imprime en el monitor serie (`[OI] "..."`), así que
aunque un comando no se entienda, ves exactamente qué escuchó.

---

## 7. Usar Home Assistant en lugar de Adafruit IO

El código MQTT es idéntico. El **usuario y la clave** del broker se ponen desde el
portal (campos "Adafruit IO"). Solo cambia el **broker** en el `.ino`
(sección `1. CONSTANTES...`):

```cpp
#define AIO_SERVER      "192.168.1.50"   // IP de tu broker (Mosquitto / HA)
#define AIO_SERVERPORT  1883
```

Y, si quieres otros *topics*, edítalos en la función `setupMqtt()` del `.ino`:

```cpp
topicBrillo = "casa/luz/brillo";   // en vez de cfg.aioUser + "/feeds/brillo"
topicLuz    = "casa/luz/estado";
```

En Home Assistant, define una `light` MQTT que use `casa/luz/estado` (ON/OFF) y
`casa/luz/brillo` (0–100) como `brightness`.

---

## 8. Cómo funciona la "wake word"

Para mantener el proyecto en **Arduino puro** y **gratis**, la palabra de activación se
verifica sobre el texto que devuelve wit.ai (no es una red neuronal offline). Ventajas:
sencillo y reconoce una palabra real hablada. Contrapartida: necesita internet también
para el wake word.

La grabación **empieza 350 ms antes** de que detecte voz (`PREROLL_MS`), porque el
disparo por energía llega cuando ya has empezado a hablar: sin ese margen la primera
sílaba se pierde y «casita» llegaba a wit.ai como «sita».

La comparación es **tolerante a un error de transcripción**: se quitan mayúsculas,
tildes y signos, y se admite **una letra de diferencia** (dos si la palabra tiene 7+
letras). Así «cosita», «gacita» o «casitas» cuentan como «casita».

**Elegir una buena wake word:** que tenga **3 o más sílabas** y no se parezca a
palabras comunes. `computadora`, `asistente` o `casita` funcionan; evita monosílabos.
Si la tuya falla mucho, mira en el serie la línea `[OI]` para ver cómo la escribe
wit.ai realmente y usa esa grafía en el portal.

**Mejora offline (opcional):** para un wake word 100 % local usa **ESP-SR / WakeNet**
de Espressif (corre nativo en el S3), o entrena un modelo de *keyword spotting* en
**Edge Impulse** y expórtalo como librería Arduino. Ambos van sobre ESP-IDF/mayor
complejidad; este sketch es el punto de partida sencillo.

---

## 9. Problemas comunes

| Síntoma                                   | Solución                                                        |
|-------------------------------------------|-----------------------------------------------------------------|
| Se dispara solo con ruido                 | Ya se filtra: verás `[RUIDO] descartado` sin gastar petición. Si molesta, sube `VAD_FACTOR` o `MIN_VOZ_MS`. |
| No detecta tu voz                         | Baja `VAD_FACTOR`, sube `MIC_GAIN` o acércate al micrófono.    |
| wit.ai devuelve texto vacío               | Sube `MIC_GAIN`; revisa cableado SD/SCK/WS y `L/R` a GND.      |
| `wit.ai HTTP 401`                         | Token mal copiado: pon el **Server** Access Token en el portal, no el Client. |
| No conecta MQTT (`connectErrorString`)    | Revisa usuario/Active Key en el portal y que existan los feeds. |
| Se reinicia al grabar                     | Falta PSRAM: actívala en Herramientas o baja `MAX_UTTERANCE_S`. |
| No reconoce la wake word                  | Mira la línea `[OI]` del serie: usa en el portal la grafía exacta que devuelve wit.ai. Elige una palabra de 3+ sílabas. |
| Va lento (más de 6 s)                     | Di la wake word y la orden **seguidas** (un solo viaje a wit.ai). Revisa la señal WiFi. |
| El LED no enciende                        | Tu placa usa otro pin: cambia `RGB_LED_PIN` de 48 a 38, o ponlo en −1. |
| No aparece COM16                          | Instala el driver USB (CH343/CP210x) y usa el puerto USB-UART.  |
| Vuelve a abrir el AP aunque la clave sea correcta | Mira el aviso rojo del portal / el Monitor Serie: ahí sale el motivo real. Ver tabla de abajo. |
| `vozagente.local` no abre                  | Usa la IP. En Android el mDNS no siempre funciona.             |

**Motivos de fallo de WiFi** (el portal los traduce, el serie muestra también el código):

| Mensaje                                    | Qué hacer                                                       |
|--------------------------------------------|-----------------------------------------------------------------|
| Contraseña incorrecta                      | Marca *Ver contraseña* en el portal: casi siempre es un **espacio de más** que mete el teclado del celular, o mayúsculas cambiadas por el autocorrector. |
| No se encontró la red                      | El ESP32 **solo usa 2.4 GHz**. Si tu router publica la misma red en 5 GHz, entra al panel del router y activa/separa la banda de 2.4 GHz. |
| El router rechazó la asociación            | Filtro MAC activo o demasiados dispositivos conectados.         |
| Señal débil o inestable                    | Acerca la placa al router (por debajo de −75 dBm falla mucho).  |

La placa ahora conecta indicando **canal y BSSID** del router, reintenta 3 veces y acepta
routers WPA/WPA2/WPA3-mixto; también **se reconecta sola** si el WiFi se cae en marcha.

---

## 10. Nota de seguridad

`WiFiClientSecure::setInsecure()` omite la validación del certificado TLS de wit.ai
(suficiente para un proyecto casero). Para producción, fija el certificado raíz con
`client.setCACert(...)`. No compartas tus tokens (`WIT_TOKEN`, `AIO_KEY`) en repos públicos.
