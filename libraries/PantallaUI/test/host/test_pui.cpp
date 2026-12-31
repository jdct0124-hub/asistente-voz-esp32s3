/*
 * test_pui.cpp — Tests de host de PantallaUI (sin Arduino).
 *
 *   sh test/host/run_tests.sh
 *
 * Todo lo de la librería es C++ puro sobre un búfer RGB565: se prueba en el
 * PC dibujando en un lienzo con un borde centinela alrededor.
 */
#include <cstdio>
#include <cstring>
#include <vector>

#include "../../src/PantallaUI.h"

static int s_fallos = 0, s_ok = 0;
#define CHECK(c)                                                                  \
    do {                                                                          \
        if (c) s_ok++;                                                            \
        else { s_fallos++; std::printf("  FALLO %s:%d  %s\n", __FILE__, __LINE__, #c); } \
    } while (0)
#define CHECK_EQ(a, b)                                                            \
    do {                                                                          \
        const long long va = (long long)(a), vb = (long long)(b);                 \
        if (va == vb) s_ok++;                                                     \
        else { s_fallos++; std::printf("  FALLO %s:%d  %s = %lld, esperado %lld\n", __FILE__, __LINE__, #a, va, vb); } \
    } while (0)

using namespace pui;

constexpr uint16_t BLANCO = 0xFFFF, NEGRO = 0x0000, CENTINELA = 0x1234;

/* Lienzo de w x h dentro de un búfer con 4 px de margen centinela. */
struct Banco {
    int w, h;
    std::vector<uint16_t> mem;
    std::vector<uint16_t> vista;
    Banco(int w_, int h_, uint16_t fondo) : w(w_), h(h_), mem((size_t)(w_ + 8) * (h_ + 8), CENTINELA), vista((size_t)w_ * h_) {
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) at(x, y) = fondo;
    }
    uint16_t& at(int x, int y) { return mem[(size_t)(y + 4) * (w + 8) + (x + 4)]; }
    /* El lienzo necesita filas contiguas de ancho w: se copia ida y vuelta. */
    template <class F> void dibuja(F f) {
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) vista[(size_t)y * w + x] = at(x, y);
        Lienzo L(vista.data(), (int16_t)w, (int16_t)h);
        f(L);
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++) at(x, y) = vista[(size_t)y * w + x];
    }
    bool centinelaIntacto() {
        for (int y = -4; y < h + 4; y++)
            for (int x = -4; x < w + 4; x++)
                if ((x < 0 || y < 0 || x >= w || y >= h) && at(x, y) != CENTINELA) return false;
        return true;
    }
    int distintos(uint16_t fondo, int x0 = 0, int y0 = 0, int x1 = -1, int y1 = -1) {
        if (x1 < 0) x1 = w;
        if (y1 < 0) y1 = h;
        int n = 0;
        for (int y = y0; y < y1; y++)
            for (int x = x0; x < x1; x++) n += at(x, y) != fondo;
        return n;
    }
    int maxX(uint16_t fondo) {
        int m = -1;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
                if (at(x, y) != fondo && x > m) m = x;
        return m;
    }
};

static void testColor() {
    std::printf("color\n");
    CHECK_EQ(mezcla(BLANCO, NEGRO, 255), BLANCO);
    CHECK_EQ(mezcla(BLANCO, NEGRO, 0), NEGRO);
    CHECK_EQ(mezcla(BLANCO, NEGRO, 300), BLANCO);   /* se satura */
    CHECK_EQ(mezcla(BLANCO, NEGRO, -5), NEGRO);
    const uint16_t gris = mezcla(BLANCO, NEGRO, 128);
    CHECK(gris != BLANCO && gris != NEGRO);
    CHECK_EQ(gris >> 11, 16);                       /* la mitad de 31, redondeado */
    CHECK_EQ(rgb(255, 255, 255), BLANCO);
    CHECK_EQ(rgb(0, 0, 0), NEGRO);
    CHECK_EQ(rgb(255, 0, 0), 0xF800);
    /* letra: niveles extremos = fondo / frente */
    CHECK_EQ(tonoLetra(NEGRO, BLANCO, 0), BLANCO);
    CHECK_EQ(tonoLetra(NEGRO, BLANCO, 15), NEGRO);
    /* clara sobre oscuro: la corrección SUBE la cobertura frente a la mezcla lineal */
    const uint16_t lineal = mezcla(BLANCO, NEGRO, 5 * 17), corregida = tonoLetra(BLANCO, NEGRO, 5);
    CHECK((corregida >> 11) > (lineal >> 11));
    /* oscura sobre claro: sin cambio */
    CHECK_EQ(tonoLetra(NEGRO, BLANCO, 5), mezcla(NEGRO, BLANCO, 5 * 17));
}

static void testUtf8() {
    std::printf("utf8\n");
    const char* s = "a\xC3\xB1\xE2\x9C\x93";   /* a ñ ✓ */
    CHECK_EQ(siguiente(s), 'a');
    CHECK_EQ(siguiente(s), 0xF1);
    CHECK_EQ(siguiente(s), 0x2713);
    CHECK_EQ(*s, 0);
    const char* mal = "\xC3(";                 /* secuencia rota: un byte, U+FFFD */
    CHECK_EQ(siguiente(mal), 0xFFFD);
    CHECK_EQ(*mal, '(');
}

static void testMedidas() {
    std::printf("medidas\n");
    CHECK_EQ(ancho("", Estilo::PEQ), 0);
    CHECK_EQ(ancho(nullptr, Estilo::PEQ), 0);
    const int a = ancho("a", Estilo::PEQ), b = ancho("b", Estilo::PEQ);
    CHECK(a > 0);
    CHECK_EQ(ancho("ab", Estilo::PEQ), a + b);
    CHECK(ancho("Hola", Estilo::GRANDE) > ancho("Hola", Estilo::PEQ));
    CHECK(ancho("Hola", Estilo::TITULO) > 0);
    /* proporcional: la i es más estrecha que la m */
    CHECK(ancho("i", Estilo::PEQ) < ancho("m", Estilo::PEQ));
    /* lo que no tiene glifo pesa como '?' */
    CHECK_EQ(ancho("\xE4\xB8\xAD", Estilo::PEQ), ancho("?", Estilo::PEQ));   /* 中 */
    /* cabe: bytes enteros, sin partir un carácter de dos bytes */
    const char* t = "\xC3\xB1\xC3\xB1\xC3\xB1";   /* ñññ */
    const int una = ancho("\xC3\xB1", Estilo::PEQ);
    CHECK_EQ(cabe(t, una * 2, Estilo::PEQ), 4);
    CHECK_EQ(cabe(t, una * 2 - 1, Estilo::PEQ), 2);
    CHECK_EQ(cabe(t, 1000, Estilo::PEQ), 6);
    CHECK_EQ(cabe(t, 0, Estilo::PEQ), 0);
    CHECK(alto(Estilo::PEQ) >= 10);
    CHECK(alto(Estilo::GRANDE) > alto(Estilo::PEQ));
    CHECK(alto(Estilo::MINI) < alto(Estilo::PEQ));
    CHECK(ancho("12:03", Estilo::MINI) < ancho("12:03", Estilo::PEQ));
    /* RELOJ: cifras enormes; lo que no es cifra no pinta */
    CHECK(ancho("12:34", Estilo::RELOJ) > 120);
    CHECK(alto(Estilo::RELOJ) >= 72);
    {
        Banco r(200, 90, BLANCO);
        r.dibuja([&](Lienzo& L) { texto(L, 0, 0, "Hola", NEGRO, Estilo::RELOJ); });
        CHECK_EQ(r.distintos(BLANCO), 0);
        r.dibuja([&](Lienzo& L) { texto(L, 0, 0, "12:34", NEGRO, Estilo::RELOJ); });
        CHECK(r.distintos(BLANCO) > 500);
        CHECK(r.centinelaIntacto());
    }
}

static void testTexto() {
    std::printf("texto\n");
    Banco b(120, 30, BLANCO);
    int fin = 0;
    b.dibuja([&](Lienzo& L) { fin = texto(L, 2, 2, "Hola", NEGRO, Estilo::PEQ); });
    CHECK_EQ(fin, 2 + ancho("Hola", Estilo::PEQ));
    CHECK(b.distintos(BLANCO) > 20);
    CHECK(b.maxX(BLANCO) < fin + 1);
    CHECK(b.centinelaIntacto());

    /* recorte por el borde: no escribe fuera del lienzo */
    Banco c(20, 12, BLANCO);
    c.dibuja([&](Lienzo& L) { texto(L, 10, -3, "MMMMMMMM", NEGRO, Estilo::GRANDE); });
    CHECK(c.centinelaIntacto());

    /* maxW: no pasa de x + maxW y termina en "…" */
    Banco d(200, 20, BLANCO);
    const char* largo = "Lampara del salon principal";
    d.dibuja([&](Lienzo& L) { fin = texto(L, 0, 2, largo, NEGRO, Estilo::PEQ, 60); });
    CHECK(fin <= 60);
    CHECK(d.maxX(BLANCO) < 60);
    CHECK(d.distintos(BLANCO, 0, 0, 60, 20) > 30);

    /* un texto que cabe no se toca con maxW */
    d = Banco(200, 20, BLANCO);
    d.dibuja([&](Lienzo& L) { fin = texto(L, 0, 2, "Hola", NEGRO, Estilo::PEQ, 150); });
    CHECK_EQ(fin, ancho("Hola", Estilo::PEQ));

    /* recorte del lienzo: solo dentro del rectángulo */
    Banco e(100, 30, BLANCO);
    e.dibuja([&](Lienzo& L) {
        L.recorta(10, 0, 20, 30);
        texto(L, 0, 4, "MMMMMMMMMMMMMMM", NEGRO, Estilo::GRANDE);
        L.sinRecorte();
    });
    CHECK_EQ(e.distintos(BLANCO, 0, 0, 10, 30), 0);
    CHECK_EQ(e.distintos(BLANCO, 30, 0, 100, 30), 0);
    CHECK(e.distintos(BLANCO, 10, 0, 30, 30) > 0);

    /* centrado: simétrico respecto a cx (±1) */
    Banco g(100, 20, BLANCO);
    g.dibuja([&](Lienzo& L) { textoCentrado(L, 50, 2, "Hola", NEGRO, Estilo::PEQ); });
    const int w = ancho("Hola", Estilo::PEQ);
    CHECK_EQ(g.distintos(BLANCO, 0, 0, 50 - w / 2 - 1, 20), 0);
    CHECK_EQ(g.distintos(BLANCO, 50 + w / 2 + 2, 0, 100, 20), 0);
}

static void testFormas() {
    std::printf("formas\n");
    Banco b(40, 40, BLANCO);
    b.dibuja([&](Lienzo& L) { circulo(L, 20, 20, 8, NEGRO); });
    CHECK_EQ(b.at(20, 20), NEGRO);                 /* centro lleno */
    CHECK_EQ(b.at(20, 31), BLANCO);                /* fuera */
    /* el borde lleva grises (suavizado) */
    int grises = 0;
    for (int y = 0; y < 40; y++)
        for (int x = 0; x < 40; x++) grises += b.at(x, y) != NEGRO && b.at(x, y) != BLANCO;
    CHECK(grises > 8);
    CHECK(b.centinelaIntacto());

    Banco c(60, 30, BLANCO);
    c.dibuja([&](Lienzo& L) { rectRedondeado(L, 5, 5, 50, 20, 8, NEGRO); });
    CHECK_EQ(c.at(30, 15), NEGRO);
    CHECK_EQ(c.at(5, 5), BLANCO);                  /* esquina recortada */
    CHECK_EQ(c.at(30, 5), NEGRO);                  /* borde recto lleno */
    CHECK_EQ(c.at(4, 15), BLANCO);
    CHECK_EQ(c.at(55, 15), BLANCO);
    CHECK(c.centinelaIntacto());

    /* rectángulo que se sale: recortado */
    Banco d(20, 20, BLANCO);
    d.dibuja([&](Lienzo& L) { rectRedondeado(L, -10, -10, 50, 50, 6, NEGRO); });
    CHECK(d.centinelaIntacto());
    CHECK_EQ(d.at(10, 10), NEGRO);

    Banco e(40, 40, BLANCO);
    e.dibuja([&](Lienzo& L) { anillo(L, 20, 20, 10, 2, NEGRO); });
    CHECK_EQ(e.at(20, 20), BLANCO);                /* el hueco */
    CHECK(e.at(20, 10) != BLANCO);                 /* el aro */

    Banco f(40, 40, BLANCO);
    f.dibuja([&](Lienzo& L) { linea(L, 2, 2, 37, 37, NEGRO, 2.0f); });
    CHECK(f.at(20, 20) != BLANCO);
    CHECK_EQ(f.at(35, 5), BLANCO);
    CHECK(f.centinelaIntacto());

    /* alfa global: medio tono */
    Banco g(10, 10, BLANCO);
    g.dibuja([&](Lienzo& L) { rectRedondeado(L, 0, 0, 10, 10, 0, NEGRO, 128); });
    CHECK(g.at(5, 5) != NEGRO && g.at(5, 5) != BLANCO);
}

static void testIconos() {
    std::printf("iconos\n");
    for (int lado : {24, 16}) {
        for (int i = 0; i < (int)Icono::N; i++) {
            Banco b(lado, lado, BLANCO);
            b.dibuja([&](Lienzo& L) { icono(L, (Icono)i, 0, 0, NEGRO, lado); });
            CHECK(b.distintos(BLANCO) > 10);          /* ningún icono vacío */
            CHECK(b.centinelaIntacto());
        }
    }
    Banco c(30, 30, BLANCO);
    c.dibuja([&](Lienzo& L) { iconoCentrado(L, Icono::CHECK, 15, 15, NEGRO, 24); });
    CHECK_EQ(c.distintos(BLANCO, 0, 0, 3, 30), 0);
    CHECK(c.distintos(BLANCO) > 10);
    /* lado no soportado: no pinta nada */
    Banco d(30, 30, BLANCO);
    d.dibuja([&](Lienzo& L) { icono(L, Icono::CHECK, 0, 0, NEGRO, 20); });
    CHECK_EQ(d.distintos(BLANCO), 0);
}

int main() {
    testColor();
    testUtf8();
    testMedidas();
    testTexto();
    testFormas();
    testIconos();
    std::printf("\n%d comprobaciones, %d fallos\n", s_ok + s_fallos, s_fallos);
    return s_fallos ? 1 : 0;
}
