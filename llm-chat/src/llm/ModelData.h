/*
 * ModelData.h — Modelo y tokenizador embebidos en flash.
 * ModelData.cpp lo genera tools/bin2cpp.py a partir de los .bin de models/.
 */
#ifndef LLM_MODEL_DATA_H
#define LLM_MODEL_DATA_H

#include <stddef.h>
#include <stdint.h>

extern const char* const    kModelName;
extern const uint8_t* const kModelData;
extern const size_t         kModelSize;
extern const uint8_t* const kTokenizerData;
extern const size_t         kTokenizerSize;

#endif  // LLM_MODEL_DATA_H
