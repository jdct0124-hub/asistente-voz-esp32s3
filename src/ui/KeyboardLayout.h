/*
 * KeyboardLayout.h — Teclado en pantalla: geometria, capas y mayusculas.
 *
 * Dos capas en una rejilla de 10 unidades (32 px cada una en 320 px):
 *
 *   LETRAS   q w e r t y u i o p      SIMBOLOS  1 2 3 4 5 6 7 8 9 0
 *            a s d f g h j k l n~               a' e' i' o' u' u: ? ? ! !
 *           [^] z x c v b n m [<x]            [#+=] - / : ( ) " @ [<x]
 *          [123] , [espacio] . [v] [>]         [ABC] , [espacio] . [v] [>]
 *
 *   #+=      # $ % & * _ + = < >      (v3.3: los simbolos que faltaban
 *            [ ] { } | \ ~ ^ ` €       para escribir contrasenas WiFi)
 *           [123] . , ; ' : ? ! [<x]
 *          [ABC] , [espacio] . [v] [>]
 *
 * [^] mayuscula: un toque = la siguiente letra; doble toque = bloqueo.
 * [v] oculta el teclado, [>] envia el mensaje.
 *
 * Puro (sin Arduino): la deteccion de tecla y las capas se prueban en el PC.
 */
#ifndef UI_KEYBOARD_LAYOUT_H
#define UI_KEYBOARD_LAYOUT_H

#include <stddef.h>
#include <stdint.h>

namespace kb {

enum class Action : uint8_t { NONE, CHAR, SHIFT, BACKSPACE, LAYER, SPACE, SEND, HIDE, MORE };
enum class Layer : uint8_t { LETTERS, SYMBOLS, EXTRA };
enum class Shift : uint8_t { OFF, ONCE, LOCK };

struct Key {
    int16_t     x, y, w, h;
    Action      action;
    const char* label;   /* UTF-8; en CHAR es tambien el texto que inserta */
};

constexpr int16_t kRowH   = 27;
constexpr int16_t kTopPad = 2;
constexpr int16_t kHeight = kTopPad + 4 * kRowH;   /* 110 px */
constexpr int     kMaxKeys = 40;
constexpr uint32_t kDoubleTapMs = 400;

class Layout;

/* v5 (Q2): los toques sobre el teclado, iguales en las cuatro pantallas que lo
 * usan (Chat, WiFi, Rutinas, Nuevo equipo). Antes cada una los repetia:
 *   apoyar    tecla bajo el dedo; true si es BORRAR (borra ya)
 *   deslizar  corrige la tecla antes de soltar (no con BORRAR); true si cambio
 *   repetir   mantener BORRAR: 450 ms y luego cada 70 ms; true = borra otra vez
 *   levantar  la accion de la tecla (NONE con BORRAR o sin tecla)
 * `tecla` y `repetirEn` son de la pantalla (la tecla resaltada la dibuja ella). */
constexpr uint32_t kRepetirPrimeroMs = 450, kRepetirMs = 70;
bool   apoyar(const Layout& k, int16_t x, int16_t y, uint32_t now, int& tecla, uint32_t& repetirEn);
bool   deslizar(const Layout& k, int16_t x, int16_t y, int& tecla);
bool   repetir(const Layout& k, uint32_t now, int tecla, uint32_t& repetirEn);
Action levantar(Layout& k, int tecla, char* out, size_t cap, uint32_t now);

class Layout {
public:
    explicit Layout(int16_t originY = 0) { setOrigin(originY); }
    void setOrigin(int16_t y);
    int16_t origin() const { return originY_; }

    Layer layer() const { return layer_; }
    Shift shift() const { return shift_; }
    void  setShift(Shift s) { shift_ = s; }
    void  setLayer(Layer l);

    int        count() const { return count_; }
    const Key& key(int i) const { return keys_[i]; }
    int        hit(int16_t x, int16_t y) const;   /* -1 si no hay tecla */

    /* Aplica la tecla. Para CHAR y SPACE escribe en `out` el texto a
     * insertar (UTF-8); para el resto `out` queda vacio. */
    Action press(int idx, char* out, size_t cap, uint32_t nowMs);

    /* Etiqueta a dibujar (letras en mayuscula si hay SHIFT). */
    void labelFor(int idx, char* out, size_t cap) const;

private:
    void build();
    Key      keys_[kMaxKeys] = {};
    int      count_ = 0;
    int16_t  originY_ = 0;
    Layer    layer_ = Layer::LETTERS;
    Shift    shift_ = Shift::OFF;
    uint32_t lastShiftMs_ = 0;
    bool     shiftTapped_ = false;
};

}  // namespace kb

#endif  // UI_KEYBOARD_LAYOUT_H
