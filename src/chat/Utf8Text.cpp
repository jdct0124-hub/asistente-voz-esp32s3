#include "Utf8Text.h"

#include <string.h>

namespace text {

int decodeUtf8(const char* s, uint32_t& cp) {
    const uint8_t b0 = (uint8_t)s[0];
    if (b0 == 0) { cp = 0; return 0; }
    if (b0 < 0x80) { cp = b0; return 1; }
    int extra;
    uint32_t v;
    if ((b0 & 0xE0) == 0xC0)      { extra = 1; v = b0 & 0x1F; }
    else if ((b0 & 0xF0) == 0xE0) { extra = 2; v = b0 & 0x0F; }
    else if ((b0 & 0xF8) == 0xF0) { extra = 3; v = b0 & 0x07; }
    else { cp = 0xFFFD; return 1; }
    for (int i = 1; i <= extra; i++) {
        const uint8_t b = (uint8_t)s[i];
        if ((b & 0xC0) != 0x80) { cp = 0xFFFD; return 1; }
        v = (v << 6) | (b & 0x3F);
    }
    cp = v;
    return extra + 1;
}

uint8_t toGlyph(uint32_t cp) {
    if (cp == '\n') return '\n';
    if (cp >= 0x20 && cp < 0x7F) return (uint8_t)cp;
    switch (cp) {
        case 0x00E1: return 0xA0;  /* a tilde */
        case 0x00E9: return 0x82;  /* e tilde */
        case 0x00ED: return 0xA1;  /* i tilde */
        case 0x00F3: return 0xA2;  /* o tilde */
        case 0x00FA: return 0xA3;  /* u tilde */
        case 0x00F1: return 0xA4;  /* n virgulilla */
        case 0x00D1: return 0xA5;  /* N virgulilla */
        case 0x00FC: return 0x81;  /* u dieresis */
        case 0x00DC: return 0x9A;  /* U dieresis */
        case 0x00C9: return 0x90;  /* E tilde */
        case 0x00C1: return 'A';
        case 0x00CD: return 'I';
        case 0x00D3: return 'O';
        case 0x00DA: return 'U';
        case 0x00BF: return 0xA8;  /* abre pregunta */
        case 0x00A1: return 0xAD;  /* abre exclamacion */
        case 0x00B0: return 0xF8;  /* grado */
        case 0x00E7: return 0x87;  /* c cedilla */
        case 0x2018: case 0x2019: return '\'';
        case 0x201C: case 0x201D: return '"';
        case 0x2013: case 0x2014: return '-';
        case 0x2026: return '.';
        case 0x2713: case 0x2714: return 0xFB;   /* check -> raiz cuadrada de CP437 */
        case 0x2717: case 0x2718: return 'x';
        case 0x00B7: return 0xFA;                /* punto medio */
        case 0x00AB: return 0xAE;                /* comillas angulares (rutinas) */
        case 0x00BB: return 0xAF;
        case '\t': return ' ';
        default: return '?';
    }
}

size_t toGlyphs(const char* utf8, char* out, size_t cap) {
    size_t n = 0;
    while (*utf8 && n < cap) {
        uint32_t cp;
        const int used = decodeUtf8(utf8, cp);
        utf8 += used;
        if (cp < 0x20 && cp != '\n' && cp != '\t') continue;   /* control */
        out[n++] = (char)toGlyph(cp);
    }
    return n;
}

size_t popCodepoint(char* utf8, size_t len) {
    if (len == 0) return 0;
    size_t i = len - 1;
    while (i > 0 && ((uint8_t)utf8[i] & 0xC0) == 0x80) i--;
    utf8[i] = '\0';
    return i;
}

size_t upperCase(const char* utf8, char* out, size_t cap) {
    const size_t len = strlen(utf8);
    if (len + 1 > cap) { if (cap) out[0] = '\0'; return 0; }
    memcpy(out, utf8, len + 1);
    const uint8_t b0 = (uint8_t)out[0];
    if (b0 >= 'a' && b0 <= 'z') {
        out[0] = (char)(b0 - 32);
    } else if (b0 == 0xC3 && len >= 2) {
        const uint8_t b1 = (uint8_t)out[1];
        /* Latin-1 minusculas U+00E0..U+00FE (salvo la division U+00F7) */
        if (b1 >= 0xA0 && b1 <= 0xBE && b1 != 0xB7) out[1] = (char)(b1 - 0x20);
    }
    return len;
}

namespace {
int oneColumn(uint8_t) { return 1; }
}  // namespace

int wrap(const char* g, size_t n, int maxCols, Line* out, int maxLines) {
    if (maxCols < 1) maxCols = 1;
    return wrapPx(g, n, maxCols, oneColumn, out, maxLines);
}

int wrapPx(const char* g, size_t n, int maxW, GlyphWidth width, Line* out, int maxLines) {
    if (maxW < 1) maxW = 1;
    int count = 0;
    auto emit = [&](size_t start, size_t len) {
        if (count < maxLines) out[count] = Line{(uint16_t)start, (uint16_t)len};
        count++;
    };
    size_t i = 0;
    while (i < n) {
        const size_t start = i;
        size_t lastSpace = (size_t)-1;
        int px = 0;
        while (i < n && g[i] != '\n') {
            const int w = width((uint8_t)g[i]);
            if (px + w > maxW && i > start) break;   /* al menos un caracter por linea */
            if (g[i] == ' ') lastSpace = i;
            px += w;
            i++;
            if (px >= maxW) break;
        }
        if (i >= n || g[i] == '\n') {          /* cabe hasta el fin o el salto */
            emit(start, i - start);
            if (i < n) i++;
            continue;
        }
        if (g[i] == ' ') {                     /* el corte cae justo en un espacio */
            emit(start, i - start);
        } else if (lastSpace != (size_t)-1 && lastSpace > start) {
            emit(start, lastSpace - start);
            i = lastSpace;
        } else {                               /* palabra mas larga que la linea */
            emit(start, i - start);
            continue;
        }
        while (i < n && g[i] == ' ') i++;
    }
    return count;
}

}  // namespace text
