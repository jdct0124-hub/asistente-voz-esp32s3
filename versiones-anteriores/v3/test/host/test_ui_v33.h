/*
 * test_ui_v33.h — Tests de lo nuevo de la interfaz (v3.3 / v4.1):
 * ajuste de linea por pixeles (letra proporcional) y la capa "#+=" del
 * teclado (simbolos de contrasenas WiFi). Se incluye desde test_main.cpp.
 */
#ifndef TEST_UI_V33_H
#define TEST_UI_V33_H

#include <string>
#include <vector>

/* Ancho de prueba: 'i' = 2 px, 'm' = 8 px, espacio = 3 px, resto 5 px. */
static int anchoPrueba(uint8_t g) { return g == 'i' ? 2 : g == 'm' ? 8 : g == ' ' ? 3 : 5; }

static std::vector<std::string> wrappedPx(const char* s, int maxW) {
    text::Line lines[32];
    const size_t n = strlen(s);
    const int c = text::wrapPx(s, n, maxW, anchoPrueba, lines, 32);
    std::vector<std::string> v;
    for (int i = 0; i < c && i < 32; i++) v.emplace_back(s + lines[i].start, lines[i].len);
    return v;
}

static void testWrapPx() {
    std::printf("wrapPx\n");
    /* "hola" = 20 px, "hola que" = 20 + 3 + 15 = 38 */
    auto v = wrappedPx("hola que tal", 200);
    CHECK_EQ(v.size(), 1);
    v = wrappedPx("hola que tal", 38);
    CHECK_EQ(v.size(), 2);
    if (v.size() == 2) { CHECK_STR(v[0], "hola que"); CHECK_STR(v[1], "tal"); }
    v = wrappedPx("hola que tal", 37);              /* "hola que" ya no cabe; "que tal" = 33 si */
    CHECK_EQ(v.size(), 2);
    if (v.size() == 2) { CHECK_STR(v[0], "hola"); CHECK_STR(v[1], "que tal"); }
    /* proporcional: caben mas 'i' que 'm' en el mismo ancho */
    v = wrappedPx("iiiiiiiiii", 20);
    CHECK_EQ(v.size(), 1);
    v = wrappedPx("mmmmmmmmmm", 20);
    CHECK_EQ(v.size(), 5);                          /* palabra larga: se parte, 2 por linea */
    if (v.size() == 5) CHECK_STR(v[0], "mm");
    v = wrappedPx("uno\n\ndos", 100);               /* linea vacia conservada */
    CHECK_EQ(v.size(), 3);
    v = wrappedPx("ab   cd", 10);                   /* espacios del corte fuera */
    CHECK_EQ(v.size(), 2);
    if (v.size() == 2) { CHECK_STR(v[0], "ab"); CHECK_STR(v[1], "cd"); }
    CHECK_EQ(wrappedPx("", 50).size(), 0);
    v = wrappedPx("m", 3);                          /* ni un caracter cabe: uno por linea */
    CHECK_EQ(v.size(), 1);
    /* con el ancho de 1 por glifo, wrapPx == wrap por columnas */
    text::Line a[8], b[8];
    const char* s = "hola que tal estas";
    const int na = text::wrap(s, strlen(s), 8, a, 8);
    const int nb = text::wrapPx(s, strlen(s), 8, [](uint8_t) { return 1; }, b, 8);
    CHECK_EQ(na, nb);
    for (int i = 0; i < na && i < 8; i++) { CHECK_EQ(a[i].start, b[i].start); CHECK_EQ(a[i].len, b[i].len); }
}

static void testKeyboardExtra() {
    std::printf("teclado #+=\n");
    kb::Layout l(130);
    char out[8];
    l.press(findKey(l, "", kb::Action::LAYER), out, sizeof out, 0);
    CHECK(l.layer() == kb::Layer::SYMBOLS);
    CHECK(findKey(l, "@") >= 0);                    /* la arroba sigue a mano */
    const int more = findKey(l, "", kb::Action::MORE);
    CHECK(more >= 0);
    l.press(more, out, sizeof out, 100);
    CHECK(l.layer() == kb::Layer::EXTRA);
    for (const char* c : {"#", "$", "%", "&", "*", "_", "+", "=", "<", ">", "[", "]", "{", "}", "|", "\\", "~", "^", ";", "'"})
        CHECK(findKey(l, c) >= 0);
    for (int i = 0; i < l.count(); i++) {           /* todas dentro de pantalla y del teclado */
        const kb::Key& k = l.key(i);
        CHECK(k.x >= 0 && k.x + k.w <= 320 && k.y >= 130 && k.y + k.h <= 130 + kb::kHeight);
    }
    l.press(findKey(l, "#"), out, sizeof out, 200);
    CHECK_STR(out, "#");
    l.press(findKey(l, "", kb::Action::MORE), out, sizeof out, 300);   /* "123": vuelve a simbolos */
    CHECK(l.layer() == kb::Layer::SYMBOLS);
    l.press(findKey(l, "", kb::Action::MORE), out, sizeof out, 400);
    l.press(findKey(l, "", kb::Action::LAYER), out, sizeof out, 500);  /* "ABC": a letras */
    CHECK(l.layer() == kb::Layer::LETTERS);
}

#endif  // TEST_UI_V33_H
