/*
 * PantallaUI.h — Render 2D suavizado para pantallas RGB565 (ILI9341 y otras).
 *
 * Texto DejaVu Sans proporcional con 4 bits de alfa y corrección gamma,
 * iconos vectoriales suavizados y formas con el borde liso, sobre un búfer
 * en memoria (pui::Lienzo). Portado del render de la Calculadora_S3.
 *
 *     #include <PantallaUI.h>
 *     pui::Lienzo L(canvas.getBuffer(), canvas.width(), canvas.height());
 *     pui::texto(L, 10, 10, "Lámpara · 40%", pui::rgb(17, 27, 33), pui::Estilo::MEDIO);
 *     pui::iconoCentrado(L, pui::Icono::BOMBILLA, 30, 60, pui::rgb(0, 168, 132));
 *
 * Fuentes e iconos se regeneran con tools/gen_fuentes.py y tools/gen_iconos.py.
 */
#ifndef PANTALLA_UI_H
#define PANTALLA_UI_H

#include "pui_color.h"
#include "pui_formas.h"
#include "pui_icono.h"
#include "pui_lienzo.h"
#include "pui_texto.h"

#endif  // PANTALLA_UI_H
