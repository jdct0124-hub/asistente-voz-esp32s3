/*
 * Frame.h — Framebuffer RGB565 de pantalla completa con envio por diferencias.
 *
 * Cada fotograma se compone ENTERO en PSRAM (el panel nunca ve un "borrar y
 * pintar", que es lo que parpadea). present() lo compara con una copia del
 * ultimo fotograma enviado, por franjas de 8 filas, y solo manda por SPI el
 * tramo de columnas que cambio en cada franja. Escribir una letra en el
 * teclado mueve unos pocos miles de pixeles en vez de 76 800 (~31 ms).
 *
 * Memoria: 2 x 150 KB en PSRAM.
 */
#ifndef DISPLAY_FRAME_H
#define DISPLAY_FRAME_H

#include <Adafruit_GFX.h>
#include <stdint.h>

class Frame : public GFXcanvas16 {
public:
    Frame(uint16_t w, uint16_t h) : GFXcanvas16(w, h, /*allocate=*/false) {}
    bool allocate();
    bool ready() const { return getBuffer() != nullptr && prev_ != nullptr; }
    void present();              /* envia lo que cambio desde el ultimo present */
    void invalidate() { full_ = true; }   /* el panel se pinto por otra via */
    uint32_t lastPixels() const { return lastPixels_; }

private:
    uint16_t* prev_ = nullptr;
    bool      full_ = true;
    uint32_t  lastPixels_ = 0;
};

Frame& frame();

#endif  // DISPLAY_FRAME_H
