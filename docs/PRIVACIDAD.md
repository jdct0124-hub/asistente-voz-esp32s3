# Política de privacidad (borrador)

> **Borrador técnico.** Describe con exactitud lo que hace el firmware v5. Antes de publicarlo,
> que lo revise un abogado del país de venta (en la UE, el RGPD; en Colombia, la Ley 1581 de 2012).
> Rellena lo que va entre corchetes.

## Quién es el responsable

[Nombre o empresa], [dirección], [correo de contacto].

## Qué escucha el asistente

- El micrófono está siempre encendido, pero **el audio no sale de la placa** mientras no se dice la
  palabra de activación («Jarvis»). Esa palabra se detecta dentro de la placa, sin internet.
- Después de la palabra de activación, o al pulsar el micrófono en la pantalla, la placa graba como
  mucho 5 segundos y los envía a **wit.ai (Meta Platforms)** para convertirlos en texto. El envío va
  cifrado (TLS) y se comprueba que el servidor es el auténtico.
- La placa no guarda el audio. En memoria solo queda la última frase, que se borra al apagarla.
- [Si se usa un backend propio: «el audio pasa por nuestros servidores en [país] y se borra en
  [plazo]».]

## Qué se guarda en la placa

- El nombre y la clave de tu WiFi, el token de wit.ai y, si lo configuras, la cuenta de Adafruit IO.
- Tus equipos, rutinas y preferencias.
- Las sesiones de los navegadores que vinculaste con el PIN.
- Las causas de los últimos reinicios, para diagnóstico.

Todo se borra con **Ajustes → Restablecer de fábrica**, o manteniendo pulsado BOOT 10 segundos.

## Qué sale de tu casa

| A dónde | Qué | Cuándo |
|---|---|---|
| wit.ai (Meta) | Audio de la orden (≤ 5 s) y token | Al dar una orden por voz |
| Adafruit IO | Estado de cada equipo (encendido y nivel) | Solo si configuras una cuenta |
| Servidor de hora (NTP) | Una petición de hora | Al arrancar |
| [Servidor de actualizaciones] | Número de serie y versión | [Al buscar actualizaciones] |

No hay publicidad ni analítica, y no se venden datos.

## Tus derechos

[Acceso, rectificación, supresión… y cómo ejercerlos.] En la placa puedes borrarlo todo tú mismo
con el restablecimiento de fábrica.

## Seguridad

- La web de la placa pide un PIN que solo se ve en su pantalla.
- Las conexiones a internet van cifradas y comprueban el certificado del servidor.
- Las actualizaciones van firmadas: la placa rechaza un firmware que no sea nuestro.
