#include "ChatLog.h"

#include <string.h>

namespace chat {

namespace {

/* Longitud que cabe en `room` bytes sin partir un caracter UTF-8. */
size_t fitUtf8(const char* s, size_t len, size_t room) {
    if (len <= room) return len;
    size_t n = room;
    while (n > 0 && ((uint8_t)s[n] & 0xC0) == 0x80) n--;
    return n;
}

}  // namespace

void Log::clear() {
    first_ = count_ = 0;
    revision_++;
}

Message& Log::add(Author author, Origin origin, const char* text, uint16_t minute) {
    int idx;
    if (count_ < kCapacity) {
        idx = (first_ + count_) % kCapacity;
        count_++;
    } else {
        idx = first_;
        first_ = (first_ + 1) % kCapacity;
    }
    Message& m = items_[idx];
    m = Message{};
    m.author = author;
    m.origin = origin;
    m.minute = minute;
    const size_t len = strlen(text ? text : "");
    const size_t keep = fitUtf8(text ? text : "", len, kMaxText - 1);
    memcpy(m.text, text ? text : "", keep);
    m.text[keep] = '\0';
    m.len = (uint16_t)keep;
    m.truncated = keep < len;
    revision_++;
    return m;
}

bool Log::appendToLast(const char* piece) {
    Message* m = last();
    if (!m || !piece) return false;
    if (m->len == 0)
        while (*piece == ' ') piece++;
    const size_t len = strlen(piece);
    if (len == 0) return true;
    const size_t keep = fitUtf8(piece, len, kMaxText - 1 - m->len);
    memcpy(m->text + m->len, piece, keep);
    m->len = (uint16_t)(m->len + keep);
    m->text[m->len] = '\0';
    revision_++;
    if (keep < len) m->truncated = true;
    return keep == len;
}

const Message& Log::at(int i) const { return items_[(first_ + i) % kCapacity]; }

Message* Log::last() { return count_ ? &items_[(first_ + count_ - 1) % kCapacity] : nullptr; }

}  // namespace chat
