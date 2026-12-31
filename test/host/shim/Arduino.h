/*
 * Arduino.h (solo para los tests del PC) — lo minimo de Arduino que usan
 * command_engine.cpp y text_utils.h: String, millis(), Serial.printf,
 * constrain, isDigit. La semantica de String es la de Arduino (indexOf -1,
 * substring recortado, operator+ con numeros escribe el numero).
 */
#pragma once
#include <ctype.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <string>

class String {
public:
    String() = default;
    String(const char* s) : s_(s ? s : "") {}
    String(const std::string& s) : s_(s) {}
    String(char c) : s_(1, c) {}
    String(int v) : s_(std::to_string(v)) {}
    String(unsigned v) : s_(std::to_string(v)) {}
    String(long v) : s_(std::to_string(v)) {}
    String(unsigned long v) : s_(std::to_string(v)) {}
    String(unsigned char v) : s_(std::to_string((unsigned)v)) {}

    unsigned    length() const { return (unsigned)s_.size(); }
    const char* c_str() const { return s_.c_str(); }
    void        reserve(unsigned n) { s_.reserve(n); }
    char        operator[](unsigned i) const { return i < s_.size() ? s_[i] : 0; }
    char&       operator[](unsigned i) { return s_[i]; }
    char        charAt(unsigned i) const { return (*this)[i]; }

    int indexOf(char c, unsigned from = 0) const { return pos(s_.find(c, from)); }
    int indexOf(const String& t, unsigned from = 0) const { return pos(s_.find(t.s_, from)); }
    int indexOf(const char* t, unsigned from = 0) const { return pos(s_.find(t, from)); }
    int lastIndexOf(const char* t) const { return pos(s_.rfind(t)); }
    String substring(unsigned a) const { return a < s_.size() ? String(s_.substr(a)) : String(); }
    String substring(unsigned a, unsigned b) const {
        if (a > b) { unsigned t = a; a = b; b = t; }
        if (a >= s_.size()) return String();
        return String(s_.substr(a, (b > s_.size() ? s_.size() : b) - a));
    }
    bool endsWith(const char* t) const {
        const size_t n = strlen(t);
        return s_.size() >= n && s_.compare(s_.size() - n, n, t) == 0;
    }
    bool startsWith(const char* t) const { return s_.rfind(t, 0) == 0; }
    void replace(const char* a, const char* b) {
        const size_t la = strlen(a), lb = strlen(b);
        for (size_t p = s_.find(a); la && p != std::string::npos; p = s_.find(a, p + lb)) s_.replace(p, la, b);
    }
    void trim() {
        size_t i = 0, j = s_.size();
        while (i < j && isspace((unsigned char)s_[i])) i++;
        while (j > i && isspace((unsigned char)s_[j - 1])) j--;
        s_ = s_.substr(i, j - i);
    }
    long toInt() const { return atol(s_.c_str()); }
    bool equalsIgnoreCase(const String& o) const { return strcasecmp(s_.c_str(), o.s_.c_str()) == 0; }

    String& operator+=(const String& o) { s_ += o.s_; return *this; }
    String& operator+=(const char* o) { s_ += o; return *this; }
    String& operator+=(char c) { s_ += c; return *this; }
    bool operator==(const String& o) const { return s_ == o.s_; }
    bool operator==(const char* o) const { return s_ == o; }
    bool operator!=(const String& o) const { return s_ != o.s_; }
    bool operator!=(const char* o) const { return s_ != o; }

    friend String operator+(const String& a, const String& b) { return String(a.s_ + b.s_); }
    friend String operator+(const String& a, const char* b) { return String(a.s_ + b); }
    friend String operator+(const char* a, const String& b) { return String(std::string(a) + b.s_); }
    friend String operator+(const String& a, char b) { return String(a.s_ + b); }
    friend String operator+(const String& a, int b) { return a + String(b); }
    friend String operator+(const String& a, unsigned b) { return a + String(b); }
    friend String operator+(const String& a, unsigned char b) { return a + String(b); }

private:
    static int  pos(size_t p) { return p == std::string::npos ? -1 : (int)p; }
    std::string s_;
};

struct HostSerial {
    int printf(const char* f, ...) {
        if (!getenv("HOST_TEST_VERBOSE")) return 0;
        va_list ap;
        va_start(ap, f);
        const int n = vprintf(f, ap);
        va_end(ap);
        return n;
    }
    void println(const char* s) { if (getenv("HOST_TEST_VERBOSE")) puts(s); }
};
extern HostSerial Serial;

uint32_t millis();
inline bool isDigit(char c) { return c >= '0' && c <= '9'; }
template <class T, class A, class B>
inline T constrain(T v, A lo, B hi) { return v < (T)lo ? (T)lo : (v > (T)hi ? (T)hi : v); }
