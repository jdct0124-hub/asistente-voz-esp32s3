# PantallaUI

Render 2D suavizado para pantallas RGB565 (ILI9341 de 320×240 y otras). Es el render de la
**Calculadora_S3** (`src/hal/aa.*`, `letra_aa.*`, `iconos.h`) convertido en librería para usarlo en
cualquier proyecto con pantalla.

- **Texto**: DejaVu Sans proporcional, 4 bits de alfa por píxel, con corrección gamma para letra
  clara sobre fondo oscuro. 9 estilos: 8, 10, 13, 17, 18 y 24 px (normal y negrita) y `RELOJ`, de 72 px
  con solo cifras y `:` (para relojes grandes ocupando poca flash). UTF-8, con tildes,
  ñ, ¿, ¡, ✓, ✗, «» y €.
- **Iconos**: 35 iconos vectoriales en 24 px y 16 px, teñidos al dibujar.
- **Formas**: círculo, anillo, rectángulo redondeado, marco y línea, con el borde suavizado y alfa global.

No conoce el panel: dibuja en un búfer en memoria y la mezcla se hace con lo que hay debajo de
verdad. Se prueba en el PC.

## Uso

```cpp
#include <PantallaUI.h>

GFXcanvas16 canvas(320, 240);            // o cualquier búfer RGB565 por filas
pui::Lienzo L(canvas.getBuffer(), 320, 240);

pui::rectRedondeado(L, 8, 8, 150, 70, 10, pui::rgb(255, 255, 255));
pui::iconoCentrado(L, pui::Icono::BOMBILLA, 30, 30, pui::rgb(0, 168, 132));
pui::texto(L, 50, 20, "Lámpara", pui::rgb(17, 27, 33), pui::Estilo::MEDIO_N, 100);  // corta con «…»
pui::texto(L, 50, 38, "Encendida · 40%", pui::rgb(102, 119, 129));
```

`y` es el borde de arriba de la celda, como en Adafruit GFX. Con `PEQ` y `GRANDE`, la línea base cae
donde la de la fuente clásica 6×8 en tamaño 1 y 2, así que sustituyen a esa fuente sin mover la
maquetación vertical.

Rendimiento: un píxel suavizado es una lectura y una escritura en el búfer. Si el búfer está en
PSRAM, compón el fotograma entero y envía solo lo que cambió (ver `Frame` en el asistente de voz).

## Regenerar fuentes e iconos

Necesitas Python 3 con Pillow y matplotlib (la DejaVu se toma de la copia que trae matplotlib).

```sh
python -X utf8 tools/gen_fuentes.py --vista muestra.png   # src/gen/pui_fuentes.*
python -X utf8 tools/gen_iconos.py  --vista hoja.png      # src/gen/pui_iconos.*
python -X utf8 tools/gen_gamma.py                         # src/gen/pui_gamma.h
```

Para añadir un carácter, ponlo en `EXTRA` de `gen_fuentes.py`. Para añadir un icono, dibújalo con
las primitivas de `gen_iconos.py` y añádelo a `ICONOS`. Los archivos de `src/gen/` no se editan a mano.

## Tests

```sh
sh test/host/run_tests.sh
```

## Licencias

DejaVu Sans: Bitstream Vera Fonts Copyright (c) 2003 Bitstream, Inc.; los cambios de DejaVu son de
dominio público. Licencia libre que permite incrustarla y modificarla
(https://dejavu-fonts.github.io/License.html).
