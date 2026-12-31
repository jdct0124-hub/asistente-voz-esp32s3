#include "Theme.h"

namespace theme {

namespace {

struct Acento {
    const char* nombre;
    uint16_t    principal;   /* botones, interruptores, iconos activos */
    uint16_t    oscuro;      /* cabecera del modo claro */
};

/* El verde es el de siempre (WhatsApp). Los demas, con la misma luminosidad
 * aproximada para que el blanco encima se lea igual de bien. */
const Acento kAcento[kAcentos] = {
    {"Verde", rgb565(0x00, 0xA8, 0x84), rgb565(0x00, 0x80, 0x69)},
    {"Azul", rgb565(0x1E, 0x7B, 0xE0), rgb565(0x17, 0x5C, 0xAD)},
    {"Morado", rgb565(0x8B, 0x5C, 0xD6), rgb565(0x65, 0x3D, 0xA8)},
    {"Naranja", rgb565(0xE8, 0x7A, 0x14), rgb565(0xB0, 0x56, 0x08)},
    {"Rosa", rgb565(0xE0, 0x40, 0x78), rgb565(0xAD, 0x27, 0x58)},
    {"Turquesa", rgb565(0x00, 0x96, 0xA8), rgb565(0x00, 0x6E, 0x7C)},
};

bool    s_oscuro = false;
uint8_t s_acento = 0;

/* frente sobre fondo, t = 0..255 de frente */
uint16_t mezcla(uint16_t f, uint16_t b, int t) {
    const int r = ((f >> 11) * t + (b >> 11) * (255 - t) + 127) / 255;
    const int g = (((f >> 5) & 63) * t + ((b >> 5) & 63) * (255 - t) + 127) / 255;
    const int bl = ((f & 31) * t + (b & 31) * (255 - t) + 127) / 255;
    return (uint16_t)((r << 11) | (g << 5) | bl);
}

constexpr uint16_t BLANCO = rgb565(0xFF, 0xFF, 0xFF);

}  // namespace

uint16_t HEADER, HEADER_TEXT, HEADER_SUB, AVATAR, AVATAR_FG;
uint16_t CHAT_BG, CHAT_DOODLE, BUBBLE_OUT, BUBBLE_IN, SHADOW, TEXT, META, TICK_BLUE, CHIP, CHIP_TEXT, SERIAL_TAG;
uint16_t INPUT_BAR, INPUT_FIELD, PLACEHOLDER, SEND, CURSOR;
uint16_t KB_BG, KEY, KEY_SPECIAL, KEY_PRESSED, KEY_SHADOW, KEY_TEXT;
uint16_t PAGE, DIVIDER, SECTION, VALUE, SWITCH_OFF, DANGER, ROUND_BTN, ROUND_HI;
uint16_t SURFACE, CARD_SHADOW, TILE_ON, ICON_OFF, WARN;
uint16_t KNOB;
uint16_t QR_DARK, QR_LIGHT;

bool sanitize(Apariencia& a) {
    bool cambio = false;
    if ((uint8_t)a.modo > (uint8_t)Modo::AUTO) { a.modo = Modo::CLARO; cambio = true; }
    if (a.acento >= kAcentos) { a.acento = 0; cambio = true; }
    if (a.reposo >= kReposos) { a.reposo = 3; cambio = true; }
    return cambio;
}

bool esOscuro(Modo m, uint16_t minuto) {
    if (m == Modo::OSCURO) return true;
    if (m == Modo::CLARO) return false;
    return minuto >= 19 * 60 || minuto < 7 * 60;
}

void aplicar(bool oscuro, uint8_t acento) {
    if (acento >= kAcentos) acento = 0;
    s_oscuro = oscuro;
    s_acento = acento;
    const Acento& A = kAcento[acento];
    SEND = CURSOR = A.principal;
    HEADER_TEXT = BLANCO;
    TICK_BLUE = rgb565(0x53, 0xBD, 0xEB);
    QR_DARK = rgb565(0x00, 0x00, 0x00);
    QR_LIGHT = BLANCO;

    if (!oscuro) {   /* claro: la paleta de la v3 con el acento elegido */
        HEADER = A.oscuro;
        HEADER_SUB = acento == 0 ? rgb565(0xC8, 0xEE, 0xE4) : mezcla(BLANCO, A.oscuro, 200);
        AVATAR = rgb565(0xDF, 0xE5, 0xE7);
        AVATAR_FG = rgb565(0x54, 0x65, 0x6F);
        CHAT_BG = rgb565(0xEF, 0xEA, 0xE2);
        CHAT_DOODLE = rgb565(0xE6, 0xE0, 0xD6);
        BUBBLE_OUT = acento == 0 ? rgb565(0xD9, 0xFD, 0xD3) : mezcla(A.principal, BLANCO, 48);
        BUBBLE_IN = BLANCO;
        SHADOW = rgb565(0xD5, 0xD0, 0xC8);
        TEXT = rgb565(0x11, 0x1B, 0x21);
        META = rgb565(0x66, 0x77, 0x81);
        CHIP = rgb565(0xFF, 0xF3, 0xC4);
        CHIP_TEXT = rgb565(0x54, 0x65, 0x6F);
        SERIAL_TAG = rgb565(0x02, 0x7E, 0xB5);
        INPUT_BAR = rgb565(0xF0, 0xF2, 0xF5);
        INPUT_FIELD = BLANCO;
        PLACEHOLDER = rgb565(0x86, 0x96, 0xA0);
        KB_BG = rgb565(0xD1, 0xD5, 0xDB);
        KEY = BLANCO;
        KEY_SPECIAL = rgb565(0xAC, 0xB3, 0xBC);
        KEY_PRESSED = mezcla(A.principal, BLANCO, 90);
        KEY_SHADOW = rgb565(0x89, 0x8A, 0x8D);
        KEY_TEXT = rgb565(0x11, 0x1B, 0x21);
        PAGE = BLANCO;
        DIVIDER = rgb565(0xE9, 0xED, 0xEF);
        SECTION = A.oscuro;
        VALUE = rgb565(0x3B, 0x4A, 0x54);
        SWITCH_OFF = rgb565(0xC5, 0xCD, 0xD2);
        DANGER = rgb565(0xEA, 0x00, 0x38);
        ROUND_BTN = rgb565(0xE9, 0xED, 0xEF);
        ROUND_HI = acento == 0 ? rgb565(0xB6, 0xE8, 0xDA) : mezcla(A.principal, BLANCO, 75);
        SURFACE = rgb565(0xF0, 0xF2, 0xF5);
        CARD_SHADOW = rgb565(0x9A, 0xA6, 0xB0);
        TILE_ON = acento == 0 ? rgb565(0xE1, 0xF6, 0xEF) : mezcla(A.principal, BLANCO, 34);
        ICON_OFF = rgb565(0x8A, 0x99, 0xA3);
        WARN = rgb565(0xE0, 0x8A, 0x00);
        KNOB = BLANCO;
        return;
    }

    /* oscuro: grises azulados (los del modo oscuro de WhatsApp) y el acento */
    const uint16_t fondo = rgb565(0x0B, 0x14, 0x1A), panel = rgb565(0x11, 0x1B, 0x21),
                   barra = rgb565(0x20, 0x2C, 0x33), campo = rgb565(0x2A, 0x39, 0x42);
    HEADER = barra;
    HEADER_SUB = rgb565(0x8F, 0x9E, 0xA8);
    AVATAR = rgb565(0x37, 0x44, 0x4C);
    AVATAR_FG = rgb565(0xAE, 0xBA, 0xC1);
    CHAT_BG = fondo;
    CHAT_DOODLE = rgb565(0x15, 0x20, 0x27);
    BUBBLE_OUT = mezcla(A.principal, fondo, 100);
    BUBBLE_IN = barra;
    SHADOW = rgb565(0x05, 0x0A, 0x0D);
    TEXT = rgb565(0xE9, 0xED, 0xEF);
    META = rgb565(0x8F, 0x9E, 0xA8);
    CHIP = rgb565(0x18, 0x22, 0x29);
    CHIP_TEXT = rgb565(0xC9, 0xD1, 0xD6);
    SERIAL_TAG = rgb565(0x53, 0xBD, 0xEB);
    INPUT_BAR = barra;
    INPUT_FIELD = campo;
    PLACEHOLDER = rgb565(0x8F, 0x9E, 0xA8);
    KB_BG = rgb565(0x17, 0x21, 0x28);
    KEY = rgb565(0x3A, 0x48, 0x51);
    KEY_SPECIAL = campo;
    KEY_PRESSED = mezcla(A.principal, rgb565(0x3A, 0x48, 0x51), 140);
    KEY_SHADOW = rgb565(0x05, 0x0A, 0x0D);
    KEY_TEXT = rgb565(0xE9, 0xED, 0xEF);
    PAGE = panel;
    DIVIDER = rgb565(0x22, 0x2E, 0x35);
    SECTION = mezcla(A.principal, BLANCO, 215);   /* el acento, un poco mas claro para leerse */
    VALUE = rgb565(0xC9, 0xD1, 0xD6);
    SWITCH_OFF = rgb565(0x45, 0x55, 0x5F);
    DANGER = rgb565(0xF1, 0x5C, 0x6D);
    ROUND_BTN = campo;
    ROUND_HI = mezcla(A.principal, panel, 90);
    SURFACE = fondo;
    CARD_SHADOW = rgb565(0x00, 0x00, 0x00);
    TILE_ON = mezcla(A.principal, panel, 50);
    ICON_OFF = rgb565(0x8F, 0x9E, 0xA8);
    WARN = rgb565(0xF0, 0xA0, 0x30);
    KNOB = rgb565(0xE9, 0xED, 0xEF);
}

bool oscuro() { return s_oscuro; }
uint8_t acento() { return s_acento; }

const char* nombreAcento(uint8_t i) { return kAcento[i < kAcentos ? i : 0].nombre; }
uint16_t muestraAcento(uint8_t i) { return kAcento[i < kAcentos ? i : 0].principal; }

namespace {
const uint16_t    kSegReposo[kReposos] = {0, 30, 60, 120, 300, 600};
const char* const kNombreReposo[kReposos] = {"nunca", "30 s", "1 min", "2 min", "5 min", "10 min"};
}  // namespace

uint16_t segundosReposo(uint8_t i) { return i < kReposos ? kSegReposo[i] : 0; }
const char* nombreReposo(uint8_t i) { return kNombreReposo[i < kReposos ? i : 0]; }

const char* nombreModo(Modo m) {
    switch (m) {
        case Modo::OSCURO: return "oscuro";
        case Modo::AUTO: return "auto";
        default: return "claro";
    }
}

namespace {
/* la paleta existe desde el arranque, antes de leer las preferencias */
struct Inicio {
    Inicio() { aplicar(false, 0); }
} s_inicio;
}  // namespace

}  // namespace theme
