/*
 * Tests del modelo int8 (ModelQ8) y de la sesion de chat (ChatSession).
 *
 * ModelQ8 se compara con runq.c de llama2.c sobre stories260K convertido a
 * Q8 (test/host/v0_a_q8.py, grupos de 4). Textos de referencia generados con:
 *     runq stories260K_q8.bin -z tok512.bin -t <T> -p <P> -s <S> -n <N> -i "Once upon a time"
 *
 * ChatSession se prueba con un modelo de mentira que devuelve la respuesta
 * que le dictamos y apunta cada (token, posicion) que procesa: asi se ve que
 * la cache se reutiliza entre turnos, que la historia se olvida cuando no
 * cabe y que cada turno acaba en salto de linea.
 */
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/config/Perfil.h"
#if CON_LLM
#include "../../src/llm/ChatSession.h"
#include "../../src/llm/LlamaQ8.h"
#include "test_util.h"

static std::vector<uint8_t> readAll(const std::string& path) {
    std::vector<uint8_t> v;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return v;
    std::fseek(f, 0, SEEK_END);
    v.resize((size_t)std::ftell(f));
    std::fseek(f, 0, SEEK_SET);
    if (std::fread(v.data(), 1, v.size(), f) != v.size()) v.clear();
    std::fclose(f);
    return v;
}

static void* zalloc(size_t n) { return std::calloc(1, n ? n : 1); }

void testQ8(const std::string& dir) {
    std::printf("q8\n");
    std::vector<uint8_t> file = readAll(dir + "/stories260K_q8.bin"), tok = readAll(dir + "/tok512.bin");
    llm::ModelQ8 m;
    llm::Tokenizer t;
    llm::Sampler s;
    CHECK(m.load(file.data(), file.size(), zalloc));
    CHECK(t.load(tok.data(), tok.size(), m.config().vocab_size, zalloc));
    CHECK(s.init(m.config().vocab_size, zalloc));
    if (g_fail) return;
    CHECK_EQ(m.groupSize(), 4);
    CHECK_EQ(m.config().hidden_dim, 172);
    CHECK(m.paramCount() > 250000 && m.paramCount() < 270000);
    CHECK(!m.load(file.data(), 300, zalloc));                      /* truncado */

    llm::Generator g(m, t, s);
    CHECK(g.init(zalloc));
    auto run = [&](float temp, float topp, uint64_t seed, int steps) {
        s.temperature = temp; s.topp = topp; s.rng = seed;
        int toks[64];
        const int P = t.encode("Once upon a time", true, false, toks, 64);
        std::string out;
        g.start("Once upon a time", steps - P + 1);
        char piece[64];
        while (g.next(piece, sizeof piece)) out += piece;
        return out;
    };
    CHECK_STR(run(0.0f, 0.9f, 1, 120),
              ", there was a little girl named Lily. She loved to play outside in the park. One day, "
              "she saw a big, red ball. She wanted to play with it, but it was too high.\nLily's mom "
              "said, \"Lily, let's go to the park.\" Lily was sad and didn't know what to do. She said, "
              "\"I want to play with your ball, but");
    CHECK_STR(run(0.8f, 0.9f, 42, 90),
              ", there was a little boy named Timmy. Timmy loved to play with his ball and make it fun. "
              "One day, Timmy's mom asked him to take it away from the park. Timmy said, \"Mommy, he's "
              "shiny. We need to clean up the ball.");

    /* el matmul de referencia contra una cuenta a mano */
    const int8_t xq[8] = {1, 2, 3, 4, -1, -2, -3, -4};
    const float xs[2] = {0.5f, 2.0f};
    const int8_t wq[16] = {1, 1, 1, 1, 1, 1, 1, 1, 2, 0, 0, 0, 0, 0, 0, 1};
    const float ws[4] = {1.0f, 1.0f, 3.0f, 1.0f};
    llm::QTensor w{wq, ws};
    float out[2];
    llm::matmulQ8Ref(out, xq, xs, w, 8, 2, 4);
    CHECK(std::fabs(out[0] - (10 * 0.5f + -10 * 2.0f)) < 1e-6f);
    CHECK(std::fabs(out[1] - (2 * 3 * 0.5f + -4 * 2.0f)) < 1e-6f);
}

/* ── ChatSession con modelo y tokenizador de juguete ─────────────────── */

namespace {

/* vocabulario: 0 <unk>, 1 <s>, 2 </s>, 3..258 bytes <0xXX>, despues piezas */
std::vector<std::string> toyPieces() {
    std::vector<std::string> v = {"<unk>", "\n<s>\n", "\n</s>\n"};
    char b[8];
    for (int i = 0; i < 256; i++) { std::snprintf(b, sizeof b, "<0x%02X>", i); v.push_back(b); }
    for (const char* p : {"<d>", "<e>", "<u>", "<b>", "<c>", " ", " hola", " enciende", " Lampara", " nada", " ok"})
        v.push_back(p);
    return v;
}

std::vector<uint8_t> toyTokenizerBin(const std::vector<std::string>& pieces) {
    std::vector<uint8_t> out;
    auto put = [&](const void* p, size_t n) { out.insert(out.end(), (const uint8_t*)p, (const uint8_t*)p + n); };
    uint32_t maxLen = 0;
    for (auto& s : pieces) maxLen = std::max<uint32_t>(maxLen, (uint32_t)s.size());
    put(&maxLen, 4);
    for (size_t i = 0; i < pieces.size(); i++) {
        float score = pieces[i].size() > 1 && pieces[i][0] == ' ' ? 10.0f + (float)pieces[i].size() : 0.0f;
        uint32_t len = (uint32_t)pieces[i].size();
        put(&score, 4);
        put(&len, 4);
        put(pieces[i].data(), len);
    }
    return out;
}

struct ToyModel : llm::Transformer {
    llm::Config cfg{8, 8, 1, 1, 1, 0, 128};
    std::vector<float> logits;
    std::vector<int>   script;      /* respuesta: script[k] sale del forward en genStart + k */
    int                genStart = 0;
    std::vector<std::pair<int, int>> calls;
    const llm::Config& config() const override { return cfg; }
    float* forward(int token, int pos) override {
        calls.push_back({token, pos});
        std::fill(logits.begin(), logits.end(), 0.0f);
        const int k = pos - genStart;
        logits[k >= 0 && k < (int)script.size() ? script[k] : 0] = 20.0f;
        return logits.data();
    }
};

}  // namespace

void testChatSession(const std::string& dir) {
    std::printf("chat\n");
    auto pieces = toyPieces();
    auto bin = toyTokenizerBin(pieces);
    auto id = [&](const char* p) {
        for (size_t i = 0; i < pieces.size(); i++) if (pieces[i] == p) return (int)i;
        return -1;
    };
    ToyModel m;
    m.cfg.vocab_size = (int)pieces.size();
    m.logits.resize(pieces.size());
    llm::Tokenizer t;
    llm::Sampler s;
    CHECK(t.load(bin.data(), bin.size(), (int)pieces.size(), zalloc));
    CHECK(s.init((int)pieces.size(), zalloc));
    s.temperature = 0.0f;
    llm::ChatSession c(m, t, s);
    CHECK(c.init(zalloc));
    const int NL = id("<0x0A>"), C = id("<c>");

    /* tras startTurn, el ultimo token del contexto es <b>: de su forward sale script[0] */
    auto say = [&](std::vector<int> toks) { m.script = toks; m.genStart = c.contextTokens() - 1; };
    auto run = [&]() {
        std::string out;
        char piece[32];
        while (c.next(piece, sizeof piece)) out += piece;
        return out;
    };

    c.setDevices("Lampara:tira");
    CHECK(c.startTurn("nada", "hola", 20));
    say({C, id(" enciende"), id(" Lampara"), NL});
    CHECK_STR(run(), " enciende Lampara");
    CHECK(c.isCommand());
    CHECK(c.stopReason() == llm::ChatSession::Stop::END);
    CHECK(c.confidence() > 0.99f);
    CHECK(m.calls[0].first == 1 && m.calls[0].second == 0);     /* BOS en la posicion 0 */
    const int ctxAfter1 = c.contextTokens();
    const size_t calls1 = m.calls.size();

    /* segundo turno: NO se reprocesa la cabecera; se sigue donde se quedo */
    CHECK(c.startTurn("Lampara", "hola", 20));
    say({id(" ok"), NL});
    CHECK_STR(run(), " ok");
    CHECK(!c.isCommand());
    CHECK_EQ(m.calls[calls1].second, ctxAfter1 - 1);            /* el salto que cerro el turno 1 */
    CHECK_EQ(m.calls[calls1].first, NL);

    /* cambiar los dispositivos reinicia: la cabecera vuelve a la posicion 0 */
    c.setDevices("Motor:motor");
    const size_t calls2 = m.calls.size();
    CHECK(c.startTurn("nada", "hola", 20));
    say({id(" ok"), NL});
    run();
    CHECK(m.calls[calls2].first == 1 && m.calls[calls2].second == 0);

    /* tope de tokens: corta y el turno queda cerrado con salto */
    CHECK(c.startTurn("nada", "hola", 2));
    say({id(" ok"), id(" ok"), id(" ok"), id(" ok"), NL});
    CHECK_STR(run(), " ok ok");
    CHECK(c.stopReason() == llm::ChatSession::Stop::MAX_TOKENS);
    CHECK_EQ(c.generated(), 2);

    /* muchos turnos en un contexto de 128: en algun momento olvida y sigue */
    bool dropped = false;
    for (int i = 0; i < 12; i++) {
        CHECK(c.startTurn("nada", "hola hola hola", 8));
        dropped |= c.historyDropped();
        say({id(" ok"), NL});
        CHECK_STR(run(), " ok");
        CHECK(c.contextTokens() <= 128);
    }
    CHECK(dropped);

    /* el hook de ceder CPU se llama en CADA pasada, tambien las del prompt
     * (en la placa evita el watchdog de tareas en prompts largos) */
    static int yields = 0;
    yields = 0;
    c.setYield([] { yields++; });
    CHECK(c.startTurn("nada", "hola hola hola", 8));
    say({id(" ok"), NL});
    run();
    CHECK_EQ(yields, c.forwards());
    CHECK(c.forwards() > c.generated());   /* hubo pasadas de prompt, no solo de respuesta */
    c.setYield(nullptr);

    /* cancelar a mitad */
    CHECK(c.startTurn("nada", "hola", 20));
    say({id(" ok"), id(" ok"), id(" ok"), NL});
    char piece[32];
    CHECK(c.next(piece, sizeof piece));
    c.cancel();
    CHECK(!c.next(piece, sizeof piece));
    CHECK(c.stopReason() == llm::ChatSession::Stop::CANCELLED);

    /* sin las piezas especiales, init falla */
    llm::Tokenizer t512;
    auto tok = readAll(dir + "/tok512.bin");
    if (!tok.empty() && t512.load(tok.data(), tok.size(), 512, zalloc)) {
        ToyModel m2;
        m2.cfg.vocab_size = 512;
        m2.logits.resize(512);
        llm::ChatSession c2(m2, t512, s);
        CHECK(!c2.init(zalloc));
    }
}

#endif  // CON_LLM
