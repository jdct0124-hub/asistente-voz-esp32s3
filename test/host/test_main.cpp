/*
 * Tests de host (PC) de los modulos puros del firmware: no dependen de
 * Arduino ni de FreeRTOS.
 *
 *   sh test/host/run_tests.sh        (usa $CXX, o g++/clang++/zig c++)
 *
 * Lo mas importante: el LLM portado se compara con la salida de llama2.c
 * (run.c de Karpathy) para el MISMO modelo y la misma semilla. Los textos
 * esperados se generaron con run.c compilado en el PC:
 *     run stories260K.bin -z tok512.bin -t <T> -p <P> -s <S> -n <N> -i "<prompt>"
 * Si coinciden caracter a caracter, la aritmetica, el tokenizador y el
 * muestreo son los mismos que el original.
 */
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/chat/ChatLog.h"
#include "../../src/chat/Utf8Text.h"
#include "../../src/config/Perfil.h"
#include "../../src/llm/Llama.h"
#include "../../src/storage/PrefsData.h"
#include "../../src/ui/KeyboardLayout.h"

void testQ8(const std::string& dir);
void testChatSession(const std::string& dir);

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

/* v5 (Q2): los toques sobre el teclado que comparten las cuatro pantallas */
static void testKeyboardToques() {
    std::printf("teclado: toques\n");
    kb::Layout l(130);
    const int q = findKey(l, "q"), w = findKey(l, "w"), bs = findKey(l, "", kb::Action::BACKSPACE);
    const kb::Key &kq = l.key(q), &kw = l.key(w), &kbs = l.key(bs);
    int tecla = -1;
    uint32_t rep = 0;
    CHECK(!kb::apoyar(l, kq.x + 3, kq.y + 3, 1000, tecla, rep));
    CHECK_EQ(tecla, q);
    CHECK(kb::deslizar(l, kw.x + 3, kw.y + 3, tecla));      /* corrige a la vecina */
    CHECK_EQ(tecla, w);
    CHECK(!kb::deslizar(l, kw.x + 4, kw.y + 4, tecla));     /* la misma: nada */
    CHECK(!kb::deslizar(l, kbs.x + 3, kbs.y + 3, tecla));   /* a BORRAR no se desliza */
    CHECK(!kb::repetir(l, 99999, tecla, rep));              /* solo BORRAR repite */
    char out[8] = "";
    CHECK(kb::levantar(l, tecla, out, sizeof out, 1000) == kb::Action::CHAR);
    CHECK(!std::strcmp(out, "w") || !std::strcmp(out, "W"));
    CHECK(kb::levantar(l, -1, out, sizeof out, 1000) == kb::Action::NONE);

    CHECK(kb::apoyar(l, kbs.x + 3, kbs.y + 3, 1000, tecla, rep));   /* BORRAR: borra ya */
    CHECK_EQ(rep, 1000 + kb::kRepetirPrimeroMs);
    CHECK(!kb::repetir(l, 1000 + kb::kRepetirPrimeroMs - 1, tecla, rep));
    CHECK(kb::repetir(l, 1000 + kb::kRepetirPrimeroMs, tecla, rep));
    CHECK_EQ(rep, 1000 + kb::kRepetirPrimeroMs + kb::kRepetirMs);
    CHECK(!kb::deslizar(l, kq.x + 3, kq.y + 3, tecla));     /* desde BORRAR tampoco */
    CHECK(kb::levantar(l, tecla, out, sizeof out, 1000) == kb::Action::NONE);   /* ya borro al apoyar */
    CHECK(!kb::apoyar(l, 5, 20, 1000, tecla, rep));         /* fuera del teclado */
    CHECK_EQ(tecla, -1);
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
#include "test_seguridad.h"

/* ── Ajustes ────────────────────────────────────────────────────────── */

static void testSettings() {
    std::printf("ajustes\n");
    PrefsData s;
    CHECK(!sanitize(s));                           /* los valores por defecto ya son validos */
    s.temperature = 9.0f; s.topp = NAN; s.maxTokens = 3;
    CHECK(sanitize(s));
    CHECK(std::fabs(s.temperature - 1.5f) < 1e-6f);
    CHECK(std::fabs(s.topp - 0.5f) < 1e-6f);
    CHECK_EQ(s.maxTokens, 16);
    CHECK(std::fabs(stepTemperature(0.8f, 1) - 0.9f) < 1e-5f);
    CHECK(std::fabs(stepTemperature(0.0f, -1) - 0.0f) < 1e-6f);
    CHECK(std::fabs(stepTopp(0.95f, 1) - 1.0f) < 1e-5f);
    CHECK(std::fabs(stepTopp(1.0f, 1) - 1.0f) < 1e-5f);
    CHECK_EQ(stepMaxTokens(160, 1), 176);
    CHECK_EQ(stepMaxTokens(16, -1), 16);
    CHECK_EQ(stepMaxTokens(limits::kTokMax, 1), limits::kTokMax);
    CHECK_EQ(stepMaxTokens(100, 0), 96);           /* redondea al paso */
    CHECK(std::fabs(stepConfMin(0.6f, 1) - 0.65f) < 1e-5f);
    CHECK(std::fabs(stepConfMin(0.95f, 1) - 0.95f) < 1e-5f);
    CHECK(std::fabs(stepConfMin(0.3f, -1) - 0.3f) < 1e-5f);
    PrefsData z;
    z.tzHoras = 40;
    z.confMin = 2.0f;
    CHECK(sanitize(z));
    CHECK_EQ(z.tzHoras, limits::kTzMax);
    CHECK(std::fabs(z.confMin - limits::kConfMax) < 1e-5f);
    z.tzHoras = -30;
    CHECK(sanitize(z));
    CHECK_EQ(z.tzHoras, limits::kTzMin);
    CHECK_EQ(stepTz(-5, 1), -4);
    CHECK_EQ(stepTz(limits::kTzMax, 1), limits::kTzMax);
    CHECK_EQ(stepTz(limits::kTzMin, -1), limits::kTzMin);
}

/* v5: los bloques que guardaban la v3 y la v4 se leen y se convierten */
static void testPrefsMigrate() {
    std::printf("ajustes: migracion\n");
    PrefsData out;
    PrefsData cur;
    cur.tzHoras = 3;
    cur.useLlm = false;
    CHECK(migrate(&cur, sizeof cur, out));
    CHECK_EQ(out.tzHoras, 3);
    CHECK(!out.useLlm);
    CHECK(iguales(out, cur));

    /* v3 "P3": magic, version, showMs, serialEcho, autoCap, tzHoras */
    const uint8_t v3[8] = {0x33, 0x50, 1, 1, 0, 1, (uint8_t)(int8_t)-6, 0};
    CHECK(migrate(v3, sizeof v3, out));
    CHECK(out.showStats && !out.serialEcho && out.autoCap);
    CHECK_EQ(out.tzHoras, -6);
    CHECK_EQ(out.magic, PREFS_MAGIC);
    CHECK_EQ(out.version, PREFS_VERSION);

    /* v4 "JV": la misma forma que PrefsData, con su propio magic */
    PrefsData v4;
    v4.magic = 0x4A56;
    v4.version = 1;
    v4.temperature = 1.2f;
    v4.maxTokens = 128;
    v4.tzHoras = 9;
    CHECK(migrate(&v4, sizeof v4, out));
    CHECK(std::fabs(out.temperature - 1.2f) < 1e-5f);
    CHECK_EQ(out.maxTokens, 128);
    CHECK_EQ(out.tzHoras, 9);
    CHECK_EQ(out.magic, PREFS_MAGIC);

    /* lo que no es ninguno, o de otro tamano, no se acepta */
    CHECK(!migrate(v3, 7, out));
    CHECK(!migrate(&cur, sizeof cur - 1, out));
    PrefsData raro = cur;
    raro.magic = 0x1234;
    CHECK(!migrate(&raro, sizeof raro, out));
    PrefsData futuro = cur;
    futuro.version = 9;
    CHECK(!migrate(&futuro, sizeof futuro, out));
    CHECK(!migrate(nullptr, 0, out));

    /* saneado al migrar: una zona fuera de rango de la v3 */
    const uint8_t v3mala[8] = {0x33, 0x50, 1, 0, 1, 1, 99, 0};
    CHECK(migrate(v3mala, sizeof v3mala, out));
    CHECK_EQ(out.tzHoras, limits::kTzMax);
}

#if CON_LLM
/* ── LLM contra llama2.c ────────────────────────────────────────────── */

static std::vector<uint8_t> readFile(const char* path) {
    std::vector<uint8_t> v;
    FILE* f = std::fopen(path, "rb");
    if (!f) return v;
    std::fseek(f, 0, SEEK_END);
    v.resize((size_t)std::ftell(f));
    std::fseek(f, 0, SEEK_SET);
    if (std::fread(v.data(), 1, v.size(), f) != v.size()) v.clear();
    std::fclose(f);
    return v;
}

static void* hostAlloc(size_t bytes) { return std::calloc(1, bytes ? bytes : 1); }

struct Llm {
    std::vector<uint8_t> ckpt, tok;
    std::vector<float>   weights;
    llm::Config    cfg{};
    llm::Model     model;
    llm::Tokenizer tokenizer;
    llm::Sampler   sampler;
    llm::Generator gen{model, tokenizer, sampler};
    bool ok = false;

    explicit Llm(const std::string& dir) {
        ckpt = readFile((dir + "/stories260K.bin").c_str());
        tok = readFile((dir + "/tok512.bin").c_str());
        bool shared = false;
        if (!llm::parseHeader(ckpt.data(), ckpt.size(), cfg, shared)) return;
        /* copia alineada, como hace la placa en PSRAM */
        weights.resize(llm::weightBytes(cfg, shared) / sizeof(float));
        std::memcpy(weights.data(), ckpt.data() + sizeof(llm::Config), weights.size() * sizeof(float));
        ok = model.load(cfg, shared, weights.data(), hostAlloc) &&
             tokenizer.load(tok.data(), tok.size(), cfg.vocab_size, hostAlloc) &&
             sampler.init(cfg.vocab_size, hostAlloc) && gen.init(hostAlloc);
    }

    std::string run(const char* prompt, float t, float p, uint64_t seed, int maxNew) {
        sampler.temperature = t;
        sampler.topp = p;
        sampler.rng = seed;
        std::string out;
        if (!gen.start(prompt, maxNew)) return "<no cabe>";
        char piece[64];
        while (gen.next(piece, sizeof piece)) out += piece;
        return out;
    }
};

static std::string asciiOnly(const std::string& s) {
    std::string r;
    for (char c : s) if ((unsigned char)c < 0x80) r += c;
    return r;
}

/* run.c cuenta en -n TODAS las posiciones (prompt incluido); aqui solo los
 * tokens nuevos. Con -n N y un prompt de P tokens (BOS incluido) salen
 * N - P + 1 tokens nuevos. */
static void testLlm(const std::string& modelDir) {
    std::printf("llm\n");
    Llm m(modelDir);
    CHECK(m.ok);
    if (!m.ok) { std::printf("  (sin modelo en %s)\n", modelDir.c_str()); return; }
    CHECK_EQ(m.cfg.dim, 64); CHECK_EQ(m.cfg.n_layers, 5); CHECK_EQ(m.cfg.vocab_size, 512);
    CHECK_EQ(m.cfg.seq_len, 512);
    CHECK(m.model.paramCount() > 250000 && m.model.paramCount() < 270000);

    int toks[64];
    const int n = m.tokenizer.encode("Once upon a time", true, false, toks, 64);
    CHECK(n > 1 && toks[0] == 1);
    CHECK_EQ(m.tokenizer.encode("Once upon a time", true, false, toks, 2), -1);   /* no cabe */

    const int P = n;   /* tokens del prompt "Once upon a time" */
    CHECK_STR(m.run("Once upon a time", 0.0f, 0.9f, 1, 120 - P + 1),
              ", there was a little girl named Lily. She loved to play outside in the park. One day, "
              "she saw a big, red ball. She wanted to play with it, but it was too high.\nLily's mom "
              "said, \"Lily, let's go to the park.\" Lily was sad and didn't know what to do. She said, "
              "\"I want to play with your ball, but");

    CHECK_STR(m.run("Once upon a time", 0.8f, 0.9f, 42, 90 - P + 1),
              ", there was a little boy named Timmy. Timmy loved to play with his ball and make it fun. "
              "One day, Timmy's mom asked him to take it away from the park. Timmy said, \"I want to get "
              "it back, Timmy, it's not scared of your ball");

    /* prompt vacio: solo BOS, el modelo empieza la historia (sin espacio inicial) */
    CHECK_STR(m.run("", 1.0f, 1.0f, 7, 80),
              "Once upon a time, there was a little girl named Lily. She loved to play with her toys all "
              "day long. One sunny day, she went to the park to play with her friend, Timmy. She went to "
              "the park and saw a big sign at the sky.\n\"W");

    /* tildes por byte_fallback: run.c no imprime los bytes sueltos; se comparan sin
     * ellos. En Windows, run.c recibe el argumento en CP1252 (no UTF-8): por eso el
     * prompt de referencia lleva los bytes Latin-1 de i y n con tilde. */
    const char* es = "Hab\xED" "a una vez un ni\xF1o";
    const int pe = m.tokenizer.encode(es, true, false, toks, 64);
    CHECK_STR(asciiOnly(m.run(es, 0.0f, 0.9f, 1, 60 - pe + 1)),
              "lf. Annabys were very smarty. Annabyes, she wanted to see whatter. She");

    /* limite de tokens y cancelacion */
    m.run("Once upon a time", 0.0f, 0.9f, 1, 5);
    CHECK_EQ(m.gen.generated(), 5);
    CHECK(m.gen.stopReason() == llm::Generator::Stop::MAX_TOKENS);
    m.gen.start("Once", 50);
    char piece[64];
    CHECK(m.gen.next(piece, sizeof piece));
    m.gen.cancel();
    CHECK(!m.gen.next(piece, sizeof piece));
    CHECK(m.gen.stopReason() == llm::Generator::Stop::CANCELLED);

    /* un prompt que no cabe en el contexto se rechaza sin desbordar */
    std::string huge;
    for (int i = 0; i < 400; i++) huge += "zq ";
    CHECK(!m.gen.start(huge.c_str(), 10));
    CHECK(m.gen.stopReason() == llm::Generator::Stop::CONTEXT_FULL);

    CHECK(!llm::isPrintablePiece("\x07"));
    CHECK(llm::isPrintablePiece("\n"));
    CHECK(llm::isPrintablePiece("\xC3"));          /* mitad de un caracter: se conserva */
}

static void testHeaderValidation() {
    std::printf("cabecera\n");
    llm::Config cfg;
    bool shared;
    int32_t h[7] = {64, 172, 5, 8, 4, 512, 512};
    std::vector<uint8_t> buf(sizeof h);
    std::memcpy(buf.data(), h, sizeof h);
    CHECK(!llm::parseHeader(buf.data(), buf.size(), cfg, shared));   /* faltan los pesos */
    h[3] = 7;                                                         /* dim % heads != 0 */
    std::memcpy(buf.data(), h, sizeof h);
    CHECK(!llm::parseHeader(buf.data(), buf.size(), cfg, shared));
    CHECK(!llm::parseHeader(nullptr, 100, cfg, shared));
}

#endif  // CON_LLM

void testComandos();

int main(int argc, char** argv) {
    const std::string modelDir = argc > 1 ? argv[1] : "models";
    testUtf8();
    testWrap();
    testChatLog();
    testKeyboard();
    testKeyboardToques();
    testWrapPx();
    testKeyboardExtra();
    testTema();
    testRutinas();
    testEquipos();
    testSettings();
    testPrefsMigrate();
    testComandos();
    testSesiones();
    testHistorial();
    testPaqueteOta();
#if CON_LLM
    testHeaderValidation();
    testLlm(modelDir);
    testQ8(modelDir);
    testChatSession(modelDir);
#else
    (void)modelDir;
    std::printf("(perfil sin LLM: no se prueban los modelos)\n");
#endif
    std::printf("\n%d OK / %d fallos\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
