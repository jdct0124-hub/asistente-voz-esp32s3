# Modelos de voz (ESP-SR / WakeNet)

`srmodels.bin` va en la partición `model` (offset `0xC10000`, ver `../partitions.csv`).
Contiene dos palabras de activación, tomadas del repositorio oficial
<https://github.com/espressif/esp-sr/tree/master/model/wakenet_model>:

| Carpeta     | Palabra | Info del modelo |
|-------------|---------|-----------------|
| `wn9_jarvis_tts` | **Jarvis** (principal) | wakenet9l_tts1h8_Jarvis (entrenado con voz sintética) |
| `wn9_hiesp` | Hi ESP (alternativa) | wakeNet9_v1h24_Hi,ESP |
| `wn9_alexa` | Alexa (en disco, no empaquetada) | wakenet9l_v4h8_Alexa — se retiró porque activaba también el Echo de casa; para volver a usarla, mételo en `pack/` y reempaqueta |

Grabarlo (una sola vez): `powershell -ExecutionPolicy Bypass -File tools\flash_models.ps1 COM16`

Para cambiar o añadir palabras: descarga otra carpeta `wn9_*` del repo a `pack/`,
ejecuta `python pack_model.py -m pack -o srmodels.bin`, mueve `pack/srmodels.bin` aquí
y vuelve a grabarlo. El firmware carga la que pida `Wake::begin("alexa")` (`voice.cpp`)
y, si el AFE lo permite, una segunda como alternativa.

El paquete oficial del core Arduino (`esp32s3-libs/3.3.11/esp_sr/srmodels.bin`, 3,3 MB)
solo trae `wn9_hiesp` más MultiNet inglés; por eso se empaqueta uno propio.
