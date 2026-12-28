/*
 * logits — imprime los logits que calcula el C++ del firmware, para
 * compararlos con el modelo de entrenamiento (test/host/comparar_jax.py).
 *
 *   logits <modelo> <v0|q8> <tok1> <tok2> ...   -> una linea por posicion
 */
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "../../src/llm/LlamaQ8.h"

static void* zalloc(size_t n) { return std::calloc(1, n ? n : 1); }

int main(int argc, char** argv) {
    if (argc < 4) return 2;
    FILE* f = std::fopen(argv[1], "rb");
    if (!f) return 3;
    std::vector<uint8_t> buf;
    std::fseek(f, 0, SEEK_END);
    buf.resize((size_t)std::ftell(f));
    std::fseek(f, 0, SEEK_SET);
    if (std::fread(buf.data(), 1, buf.size(), f) != buf.size()) return 4;
    std::fclose(f);

    llm::Model m;
    llm::ModelQ8 q;
    llm::Transformer* t = nullptr;
    std::vector<float> w;
    if (argv[2][0] == 'v') {
        llm::Config c;
        bool shared;
        if (!llm::parseHeader(buf.data(), buf.size(), c, shared)) return 5;
        w.resize(llm::weightBytes(c, shared) / 4);
        std::memcpy(w.data(), buf.data() + sizeof(llm::Config), w.size() * 4);
        if (!m.load(c, shared, w.data(), zalloc)) return 6;
        t = &m;
    } else {
        if (!q.load(buf.data(), buf.size(), zalloc)) return 7;
        t = &q;
    }
    for (int i = 3; i < argc; i++) {
        float* lg = t->forward(std::atoi(argv[i]), i - 3);
        for (int k = 0; k < t->config().vocab_size; k++) std::printf("%.6g ", lg[k]);
        std::printf("\n");
    }
    return 0;
}
