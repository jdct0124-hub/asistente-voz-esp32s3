/* Macros de comprobacion compartidas por los ficheros de test. */
#ifndef TEST_UTIL_H
#define TEST_UTIL_H

#include <cstdio>
#include <string>

inline int g_fail = 0, g_pass = 0;

#define CHECK(c) do { if (c) { ++g_pass; } else { ++g_fail; \
    std::printf("  FALLO %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_EQ(a, b) do { long long _a = (long long)(a), _b = (long long)(b); \
    if (_a == _b) { ++g_pass; } else { ++g_fail; \
    std::printf("  FALLO %s:%d  %s == %s  (%lld vs %lld)\n", __FILE__, __LINE__, \
                #a, #b, _a, _b); } } while (0)
#define CHECK_STR(a, b) do { std::string _a = (a), _b = (b); \
    if (_a == _b) { ++g_pass; } else { ++g_fail; \
    std::printf("  FALLO %s:%d\n    obtenido: [%s]\n    esperado: [%s]\n", __FILE__, __LINE__, \
                _a.c_str(), _b.c_str()); } } while (0)

#endif  // TEST_UTIL_H
