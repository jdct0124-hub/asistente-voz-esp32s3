/*
 * jarvis — habla con el modelo de la placa en el PC, con el MISMO C++
 * (ModelQ8 + ChatSession) que corre en el ESP32.
 *
 *   jarvis <jarvis_q8.bin> <tok_hogar.bin> "<dispositivos>" frase1 frase2 ...
 *
 * Cada frase es un turno (con memoria de los anteriores). Imprime la
 * respuesta, si es orden, la confianza y cuantas pasadas del modelo costo.
 * Los "encendidos" se simulan: se marcan al ejecutar "enciende X".
 */
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../../src/llm/ChatSession.h"
#include "../../src/llm/LlamaQ8.h"

static std::vector<uint8_t> leer(const char* p) {
    std::vector<uint8_t> v;
    FILE* f = std::fopen(p, "rb");
    if (!f) return v;
    std::fseek(f, 0, SEEK_END);
    v.resize((size_t)std::ftell(f));
    std::fseek(f, 0, SEEK_SET);
    if (std::fread(v.data(), 1, v.size(), f) != v.size()) v.clear();
    std::fclose(f);
    return v;
}

static void* zalloc(size_t n) { return std::calloc(1, n ? n : 1); }

int main(int argc, char** argv) {
    if (argc < 5) return 2;
    auto modelo = leer(argv[1]), tok = leer(argv[2]);
    llm::ModelQ8 m;
    llm::Tokenizer t;
    llm::Sampler s;
    if (!m.load(modelo.data(), modelo.size(), zalloc)) { std::puts("modelo no carga"); return 3; }
    if (!t.load(tok.data(), tok.size(), m.config().vocab_size, zalloc) || !s.init(m.config().vocab_size, zalloc))
        return 4;
    s.temperature = 0.7f;
    s.topp = 0.9f;
    s.rng = 1234;
    llm::ChatSession c(m, t, s);
    if (!c.init(zalloc)) { std::puts("faltan piezas especiales"); return 5; }
    std::printf("modelo: %zu parametros, contexto %d\n", m.paramCount(), m.config().seq_len);
    c.setDevices(argv[3]);
    std::string encendidos = "nada";
    for (int i = 4; i < argc; i++) {
        if (!c.startTurn(encendidos.c_str(), argv[i], 64)) { std::puts("no cabe"); continue; }
        std::string out;
        char piece[64];
        while (c.next(piece, sizeof piece)) out += piece;
        std::printf("> %s\n  %s%s   [conf %.0f%%, %d pasadas]\n", argv[i], c.isCommand() ? "ORDEN:" : "", out.c_str(),
                    c.confidence() * 100, c.forwards());
    }
    return 0;
}
