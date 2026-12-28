// ============================================================================
//  text_utils.h - Normalizacion de texto en espanol y numeros hablados
// ============================================================================
#pragma once
#include <Arduino.h>

// Minusculas, sin tildes/enes, puntuacion -> espacio, espacios colapsados.
inline String normalizar(const String &s) {
  String o; o.reserve(s.length());
  bool espacioPrevio = true;
  for (size_t i = 0; i < s.length(); i++) {
    unsigned char c = (unsigned char)s[i];
    char sal = 0;
    if (c == 0xC3 && i + 1 < s.length()) {
      unsigned char d = (unsigned char)s[++i];
      switch (d) {
        case 0xA1: case 0x81: sal = 'a'; break;
        case 0xA9: case 0x89: sal = 'e'; break;
        case 0xAD: case 0x8D: sal = 'i'; break;
        case 0xB3: case 0x93: sal = 'o'; break;
        case 0xBA: case 0x9A: case 0xBC: case 0x9C: sal = 'u'; break;
        case 0xB1: case 0x91: sal = 'n'; break;
        default: sal = 0;
      }
    } else if (c >= 'A' && c <= 'Z') sal = (char)(c + 32);
    else if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) sal = (char)c;
    else if (c == '%') { o += " % "; espacioPrevio = true; continue; }
    if (sal) { o += sal; espacioPrevio = false; }
    else if (!espacioPrevio) { o += ' '; espacioPrevio = true; }
  }
  o.trim();
  return o;
}

// Distancia de edicion (Levenshtein) acotada.
inline int distancia(const String &a, const String &b) {
  int la = a.length(), lb = b.length();
  if (abs(la - lb) > 3 || la > 30 || lb > 30) return 99;
  uint8_t prev[32], cur[32];
  for (int j = 0; j <= lb; j++) prev[j] = j;
  for (int i = 1; i <= la; i++) {
    cur[0] = i;
    for (int j = 1; j <= lb; j++) {
      uint8_t coste = (a[i - 1] == b[j - 1]) ? 0 : 1;
      uint8_t m = prev[j] + 1;
      if (cur[j - 1] + 1 < m)      m = cur[j - 1] + 1;
      if (prev[j - 1] + coste < m) m = prev[j - 1] + coste;
      cur[j] = m;
    }
    memcpy(prev, cur, lb + 1);
  }
  return prev[lb];
}

// Numero en espanol hablado ("setenta y cinco") o en cifras. -1 si no hay.
inline int numeroEnTexto(const String &t) {
  for (int i = 0; i < (int)t.length(); i++) {
    if (isDigit(t[i])) {
      int j = i; String num;
      while (j < (int)t.length() && isDigit(t[j])) num += t[j++];
      return num.toInt();
    }
  }
  struct { const char *w; int v; } dec[] = {
    {"cien", 100}, {"noventa", 90}, {"ochenta", 80}, {"setenta", 70}, {"sesenta", 60},
    {"cincuenta", 50}, {"cuarenta", 40}, {"treinta", 30}, {"veinte", 20},
    {"quince", 15}, {"diez", 10}, {"cinco", 5}, {"cero", 0}
  };
  struct { const char *w; int v; } uni[] = {
    {"nueve", 9}, {"ocho", 8}, {"siete", 7}, {"seis", 6}, {"cinco", 5},
    {"cuatro", 4}, {"tres", 3}, {"dos", 2}, {"uno", 1}, {"una", 1}
  };
  String p = " " + t + " ";
  for (auto &d : dec) {
    if (p.indexOf(String(" ") + d.w + " ") < 0) continue;
    int val = d.v;
    if (val >= 20 && val < 100)
      for (auto &u : uni) if (p.indexOf(String(" ") + u.w + " ") >= 0) { val += u.v; break; }
    return val;
  }
  for (auto &u : uni) if (p.indexOf(String(" ") + u.w + " ") >= 0) return u.v;
  return -1;
}

// true si 'palabra' aparece como palabra completa en el texto normalizado.
inline bool tienePalabra(const String &texto, const char *palabra) {
  String p = " " + texto + " ";
  return p.indexOf(String(" ") + palabra + " ") >= 0;
}
