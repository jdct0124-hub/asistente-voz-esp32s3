#include "Avisos.h"

#include <Arduino.h>
#include <string.h>

namespace avisos {

namespace {
constexpr int kMax = 6;
char s_items[kMax][120];
int  s_n = 0;
}  // namespace

void add(const char* utf8) {
    Serial.printf("[aviso] %s\n", utf8);
    if (s_n >= kMax) return;
    strlcpy(s_items[s_n++], utf8, sizeof s_items[0]);
}

int count() { return s_n; }

const char* get(int i) { return i >= 0 && i < s_n ? s_items[i] : ""; }

}  // namespace avisos
