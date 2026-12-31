# Paso a producción (fase 3)

Lo que no es código del firmware, pero hace falta para vender el asistente. Cada apartado dice qué
está hecho, qué falta y quién lo decide.

## 1. Arranque seguro y cifrado de la flash (A1)

**Estado:** documentado, **no aplicado**. Quema eFuses, que son **irreversibles**. Mal hecho, deja la
placa sin posibilidad de grabarse nunca más. Se hace en la línea de fabricación, no en la placa de
desarrollo.

Qué protege:

- **Secure Boot v2:** el chip solo arranca firmware firmado con tu clave. Sustituye a la firma
  propia de los `.avota` (que solo protege la OTA, no la grabación por USB).
- **Flash Encryption (modo release):** sin la clave del eFuse, leer la flash da basura. La clave
  WiFi, el token y las sesiones web dejan de poder sacarse con un lector.
- **NVS cifrado:** las claves de NVS se cifran con una clave guardada en una partición `nvs_keys`.

Por qué no se puede hacer con el Arduino IDE tal cual: el core de Arduino trae un bootloader y un
`sdkconfig` precompilados sin Secure Boot. Hay que compilar con **ESP-IDF + el componente
arduino-esp32** (o el `lib-builder` de Arduino), con:

```
CONFIG_SECURE_BOOT=y
CONFIG_SECURE_BOOT_V2_ENABLED=y
CONFIG_SECURE_FLASH_ENC_ENABLED=y
CONFIG_SECURE_FLASH_ENCRYPTION_MODE_RELEASE=y
CONFIG_NVS_ENCRYPTION=y
CONFIG_SECURE_BOOT_ALLOW_JTAG=n
CONFIG_SECURE_UART_ROM_DL_MODE=y          # deja el modo descarga, pero seguro
```

Procedimiento en fábrica:

1. Generar la clave de firma una vez, guardada en un HSM o una máquina sin red:
   `espsecure.py generate_signing_key --version 2 secure_boot_signing_key.pem`.
2. Generar la clave de cifrado de flash **por placa**, en el propio chip (modo release). No sale
   del chip.
3. Grabar el bootloader firmado, la tabla de particiones y la app.
4. Primer arranque: el bootloader quema los eFuses y cifra la flash. Tarda unos segundos.
5. Comprobar con `espefuse.py summary` que `SECURE_BOOT_EN` y `SPI_BOOT_CRYPT_CNT` están activos.

Riesgos:

- **Perder la clave de firma = no poder actualizar nunca más.** Hacer copia en dos sitios.
- Las OTA posteriores deben ir firmadas con la misma clave. Cuando exista Secure Boot,
  `tools/firmar_ota.py` firma con `espsecure.py sign_data` y la placa deja de necesitar
  `ClavePublica.h`.

Decisión pendiente (tuya): cuándo se pasa de ESP-IDF + Arduino como componente al build actual
del IDE.

## 2. Backend propio o voz sin internet (C5)

**Estado:** sin hacer. Es una decisión de producto, no de firmware.

Hoy cada comprador tendría que crear su cuenta de wit.ai y su cuenta de Adafruit IO y pegar los
tokens. Las dos salidas:

| | A. Backend propio | B. Voz sin internet (ESP-SR MultiNet) |
|---|---|---|
| Qué es | La placa manda el audio a **tu** servidor; él llama a wit.ai (o a otro reconocedor) con **tu** cuenta y devuelve el texto | La placa reconoce una lista fija de órdenes («enciende la luz de la sala») sin red |
| Identidad | Certificado TLS por placa, grabado en fábrica (mTLS) | No hace falta |
| Coste | Servidor + reconocedor por uso, mantenimiento 24/7 | Ninguno recurrente |
| Privacidad | El audio sale de casa (hay que decirlo y protegerlo) | El audio no sale de la placa |
| Flexibilidad | Frases libres | Unas 200 frases, nombres de equipo fijos o con fonemas |
| Firmware | Cambiar la URL de `voice.cpp` y añadir el certificado de cliente | Nuevo módulo con MultiNet en la partición `model` |

Recomendación: **B para las órdenes básicas + A opcional** para frases libres, si el modelo de
negocio lo paga. Con B el producto funciona sin cuentas y sin internet, que es lo que espera un
comprador.

Lo que ya está preparado:

- `wake.cpp` usa ESP-SR (WakeNet), así que MultiNet entra en la misma partición `model`.
- El motor de órdenes (`command_engine.cpp`) es el mismo para cualquier fuente de texto.

## 3. Hardware (sin esquemático: lista de lo que falta)

- [ ] PCB propia con un módulo **pre-certificado** (ESP32-S3-WROOM-1-N16R8) en lugar de la placa
  de desarrollo.
- [ ] Fuente especificada para los picos de WiFi (~500 mA) más los relés, y prueba de brownout
  (ver `Reinicio: BROWNOUT` en el diagnóstico).
- [ ] Pull-down o pull-up externos en cada salida, para el tiempo de arranque en que el pin está en
  alta impedancia. El firmware ya pone el nivel de reposo antes de activar la salida.
- [ ] Diodo de rueda libre y transistor en cada relé. Si se conmuta tensión de red: distancias de
  aislamiento, fusible y caja ignífuga.
- [ ] Certificaciones del país de venta: radio (el módulo certificado ayuda) y seguridad eléctrica.

Revisarlo con `pcb-design-pro` cuando exista el esquemático.

## 4. Fabricación

- **Número de serie:** `AV-XXXXXX`, de la MAC de fábrica del chip (`fabrica::numeroSerie()`).
  Sale en Ajustes, en `/api/diag` y en la prueba de fábrica.
- **Versión de hardware:** `HW_VERSION` en `config.h`. Cambiarla en cada revisión de PCB.
- **Prueba de fábrica:** por serie, `/fabrica`. En menos de 30 s comprueba la PSRAM, la flash,
  la pantalla, el táctil y el micrófono, y hace parpadear cada salida. Imprime `PASA` o `NO PASA`
  con el número de serie, para el registro de la línea.
- **Clave del portal WiFi:** cada placa genera la suya en el primer arranque y la muestra en
  pantalla. Para la etiqueta, se lee por serie en la prueba de fábrica.
- **Grabación:** `tools/compilar.ps1 -Perfil voz -Puerto COMx` y, con LLM, después
  `tools/grabar_modelo.py COMx`.

## 5. Actualizaciones (OTA)

- Firmar: `tools/compilar.ps1 -Perfil voz -Firmar` genera `firmware-<versión>-voz.avota`.
- Instalar a mano: web → Ajustes → Actualizar firmware.
- Desde un servidor: `POST /api/ota/url {"url":"https://..."}`. Se valida el certificado del
  servidor.
- Despliegue escalonado: lo hace el servidor (1 %, 10 %, 100 % de los números de serie). La placa
  ya informa versión y serie en `/api/diag`.
- La clave privada vive en `%USERPROFILE%\.asistente-ota\clave_privada.pem`. **Haz copia segura.**
  La que hay ahora es de desarrollo: para producción, genera otra en una máquina sin red.
