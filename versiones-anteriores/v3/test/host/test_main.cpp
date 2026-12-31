/*
 * Tests de host (PC) de los modulos puros del firmware de pantalla: no
 * dependen de Arduino ni de FreeRTOS (texto UTF-8, historial, teclado, ajustes).
 *
 *   sh test/host/run_tests.sh        (usa $CXX, o g++/clang++/zig c++)
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/chat/ChatLog.h"
#include "../../src/chat/Utf8Text.h"
#include "../../src/storage/PrefsData.h"
#include "../../src/ui/KeyboardLayout.h"

#include "test_util.h"

/* ── Texto UTF-8 ────────────────────────────────────────────────────── */

static std::string glyphs(const char* s) {
    char out[256];
    size_t n = text::toGlyphs(s, out, sizeof out);
    return std::string(out, n);
}

static void testUtf8() {
    std::printf("utf8\n");
    uint32_t cp;
    CHECK_EQ(text::decodeUtf8("A", cp), 1); CHECK_EQ(cp, 'A');
    CHECK_EQ(text::decodeUtf8("\xC3\xB1", cp), 2); CHECK_EQ(cp, 0xF1);
    CHECK_EQ(text::decodeUtf8("\xE2\x80\x9C", cp), 3); CHECK_EQ(cp, 0x201C);
    CHECK_EQ(text::decodeUtf8("\xF0\x9F\x98\x80", cp), 4); CHECK_EQ(cp, 0x1F600);
    CHECK_EQ(text::decodeUtf8("\xC3", cp), 1); CHECK_EQ(cp, 0xFFFD);        /* truncado */
    CHECK_EQ(text::decodeUtf8("\x80x", cp), 1); CHECK_EQ(cp, 0xFFFD);       /* continuacion suelta */
    CHECK_EQ(text::decodeUtf8("", cp), 0);

    /* "nino, cancion" con tildes -> glifos CP437 */
    CHECK_STR(glyphs("ni\xC3\xB1o"), "ni\xA4o");
    CHECK_STR(glyphs("canci\xC3\xB3n"), "canci\xA2n");
    CHECK_STR(glyphs("\xC2\xBFqu\xC3\xA9?"), "\xA8qu\x82?");
    CHECK_STR(glyphs("\xF0\x9F\x98\x80!"), "?!");                           /* emoji -> ? */
    CHECK_STR(glyphs("a\tb\x01" "c\nd"), "a bc\nd");                        /* tab, control, salto */

    char buf[16] = "ni\xC3\xB1";
    size_t len = text::popCodepoint(buf, strlen(buf));
    CHECK_EQ(len, 2); CHECK_STR(buf, "ni");
    len = text::popCodepoint(buf, len); CHECK_STR(buf, "n");
    len = text::popCodepoint(buf, len); CHECK_EQ(len, 0);
    CHECK_EQ(text::popCodepoint(buf, 0), 0);

    char up[8];
    text::upperCase("q", up, sizeof up); CHECK_STR(up, "Q");
    text::upperCase("\xC3\xB1", up, sizeof up); CHECK_STR(up, "\xC3\x91");  /* N virgulilla */
    text::upperCase("\xC3\xA1", up, sizeof up); CHECK_STR(up, "\xC3\x81");
    text::upperCase("1", up, sizeof up); CHECK_STR(up, "1");
    text::upperCase("\xC2\xBF", up, sizeof up); CHECK_STR(up, "\xC2\xBF");  /* sin mayuscula */
}

static std::vector<std::string> wrapped(const char* s, int cols) {
    text::Line lines[32];
    const size_t n = strlen(s);
    const int c = text::wrap(s, n, cols, lines, 32);
    std::vector<std::string> v;
    for (int i = 0; i < c && i < 32; i++) v.emplace_back(s + lines[i].start, lines[i].len);
    return v;
}

static void testWrap() {
    std::printf("wrap\n");
    auto v = wrapped("hola que tal", 20);
    CHECK_EQ(v.size(), 1); CHECK_STR(v[0], "hola que tal");

    v = wrapped("hola que tal estas", 8);
    CHECK_EQ(v.size(), 3);
    if (v.size() == 3) { CHECK_STR(v[0], "hola que"); CHECK_STR(v[1], "tal"); CHECK_STR(v[2], "estas"); }

    v = wrapped("abcdefghijk", 4);                  /* palabra larga: se parte */
    CHECK_EQ(v.size(), 3);
    if (v.size() == 3) { CHECK_STR(v[0], "abcd"); CHECK_STR(v[2], "ijk"); }

    v = wrapped("uno\n\ndos", 10);                  /* linea vacia conservada */
    CHECK_EQ(v.size(), 3);
    if (v.size() == 3) { CHECK_STR(v[1], ""); CHECK_STR(v[2], "dos"); }

    v = wrapped("ab   cd", 2);                      /* espacios del corte fuera */
    CHECK_EQ(v.size(), 2);
    if (v.size() == 2) { CHECK_STR(v[0], "ab"); CHECK_STR(v[1], "cd"); }

    CHECK_EQ(wrapped("", 10).size(), 0);

    text::Line few[2];
    const char* many = "a\nb\nc\nd";
    CHECK_EQ(text::wrap(many, strlen(many), 5, few, 2), 4);   /* cuenta todas, guarda 2 */
}

/* ── Historial ──────────────────────────────────────────────────────── */

static void testChatLog() {
    std::printf("chatlog\n");
    static chat::Log log;
    log.clear();
    CHECK(log.last() == nullptr);
    log.add(chat::Author::USER, chat::Origin::TOUCH, "hola", 61);
    log.add(chat::Author::BOT, chat::Origin::LOCAL, "", 61);
    CHECK_EQ(log.count(), 2);
    CHECK(log.appendToLast("  Once"));        /* espacios iniciales fuera */
    CHECK(log.appendToLast(" upon"));
    CHECK_STR(log.last()->text, "Once upon");
    CHECK_STR(log.at(0).text, "hola");

    const uint32_t rev = log.revision();
    log.appendToLast("x");
    CHECK(log.revision() != rev);

    for (int i = 0; i < chat::kCapacity + 5; i++) {
        char t[16];
        snprintf(t, sizeof t, "m%d", i);
        log.add(chat::Author::USER, chat::Origin::SERIAL_PORT, t, 0);
    }
    CHECK_EQ(log.count(), chat::kCapacity);
    CHECK_STR(log.at(0).text, "m5");          /* los 5 primeros se descartaron */
    CHECK_STR(log.last()->text, "m" + std::to_string(chat::kCapacity + 4));

    /* recorte sin partir un caracter de 2 bytes */
    std::string big(chat::kMaxText - 2, 'a');
    log.add(chat::Author::BOT, chat::Origin::LOCAL, big.c_str(), 0);
    CHECK(!log.appendToLast("\xC3\xB1\xC3\xB1"));
    CHECK_EQ(log.last()->len, chat::kMaxText - 2);   /* no cabia ni uno entero (2 bytes + '\0') */
    CHECK(log.last()->truncated);
    log.clear();
    CHECK_EQ(log.count(), 0);
}

/* ── Teclado ────────────────────────────────────────────────────────── */

static int findKey(const kb::Layout& l, const char* label, kb::Action a = kb::Action::CHAR) {
    for (int i = 0; i < l.count(); i++)
        if (l.key(i).action == a && (a != kb::Action::CHAR || strcmp(l.key(i).label, label) == 0)) return i;
    return -1;
}

static void testKeyboard() {
    std::printf("teclado\n");
    kb::Layout l(130);
    CHECK_EQ(l.count(), 10 + 10 + 9 + 6);
    for (int i = 0; i < l.count(); i++) {         /* todas dentro de pantalla y del teclado */
        const kb::Key& k = l.key(i);
        CHECK(k.x >= 0 && k.x + k.w <= 320 && k.y >= 130 && k.y + k.h <= 130 + kb::kHeight);
    }
    const int q = findKey(l, "q");
    CHECK_EQ(q, 0);
    CHECK_EQ(l.hit(l.key(q).x + 5, l.key(q).y + 5), q);
    CHECK_EQ(l.hit(16, 129), -1);                  /* encima del teclado */
    CHECK_EQ(l.hit(16, 130 + kb::kHeight), -1);    /* debajo */
    /* hueco entre q y w -> alguna de las dos, nunca nada */
    const int gap = l.hit(32, l.key(q).y + 10);
    CHECK(gap == q || gap == q + 1);

    char out[8];
    CHECK(l.press(q, out, sizeof out, 0) == kb::Action::CHAR); CHECK_STR(out, "q");

    const int shift = findKey(l, "", kb::Action::SHIFT);
    l.press(shift, out, sizeof out, 1000);
    CHECK(l.shift() == kb::Shift::ONCE);
    l.press(findKey(l, "\xC3\xB1"), out, sizeof out, 1100);
    CHECK_STR(out, "\xC3\x91");                    /* N virgulilla mayuscula */
    CHECK(l.shift() == kb::Shift::OFF);            /* solo una letra */

    l.press(shift, out, sizeof out, 2000);
    l.press(shift, out, sizeof out, 2200);         /* doble toque -> bloqueo */
    CHECK(l.shift() == kb::Shift::LOCK);
    l.press(q, out, sizeof out, 2300); CHECK_STR(out, "Q");
    l.press(q, out, sizeof out, 2400); CHECK_STR(out, "Q");
    l.press(shift, out, sizeof out, 3000);
    CHECK(l.shift() == kb::Shift::OFF);

    l.press(shift, out, sizeof out, 4000);
    l.press(shift, out, sizeof out, 5000);         /* dos toques lentos: ON y OFF */
    CHECK(l.shift() == kb::Shift::OFF);

    const int layer = findKey(l, "", kb::Action::LAYER);
    l.press(layer, out, sizeof out, 6000);
    CHECK(l.layer() == kb::Layer::SYMBOLS);
    CHECK_EQ(findKey(l, "q"), -1);
    CHECK(findKey(l, "\xC2\xBF") >= 0);            /* abre pregunta */
    CHECK(l.press(findKey(l, "", kb::Action::SPACE), out, sizeof out, 6100) == kb::Action::SPACE);
    CHECK_STR(out, " ");
    l.press(findKey(l, "", kb::Action::LAYER), out, sizeof out, 6200);
    CHECK(l.layer() == kb::Layer::LETTERS);

    l.setOrigin(10);                               /* mover el teclado mueve las teclas */
    CHECK_EQ(l.key(0).y, 10 + kb::kTopPad + 1);
}

#include "test_ui_v33.h"
#include "test_tema.h"
#include "test_rutinas.h"
#include "test_equipos.h"

/* ── Ajustes ────────────────────────────────────────────────────────── */

static void testSettings() {
    std::printf("ajustes\n");
    PrefsData s;
    CHECK(!sanitize(s));                           /* los valores por defecto ya son validos */
    CHECK_EQ(s.tzHoras, -5);
    CHECK(s.serialEcho && s.autoCap && !s.showMs);
    CHECK_EQ(stepTz(-5, 1), -4);
    CHECK_EQ(stepTz(limits::kTzMax, 1), limits::kTzMax);
    CHECK_EQ(stepTz(limits::kTzMin, -1), limits::kTzMin);
    CHECK_EQ(stepTz(0, 0), 0);
    PrefsData z;
    z.tzHoras = 40;
    CHECK(sanitize(z));
    CHECK_EQ(z.tzHoras, limits::kTzMax);
    z.tzHoras = -30;
    CHECK(sanitize(z));
    CHECK_EQ(z.tzHoras, limits::kTzMin);
}

int main() {
    testUtf8();
    testWrap();
    testChatLog();
    testKeyboard();
    testWrapPx();
    testKeyboardExtra();
    testTema();
    testRutinas();
    testEquipos();
    testSettings();
    std::printf("\n%d OK / %d fallos\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
