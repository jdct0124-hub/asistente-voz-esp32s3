#include "KeyboardLayout.h"

#include <string.h>

#include "../chat/Utf8Text.h"

namespace kb {

namespace {

struct Spec {
    const char* label;
    Action      action;
    uint8_t     halfUnits;   /* ancho en medias unidades (2 = una tecla normal) */
};

constexpr int16_t kUnitPx = 32;

#define CH(s) {s, Action::CHAR, 2}

const Spec kLetters0[] = {CH("q"), CH("w"), CH("e"), CH("r"), CH("t"), CH("y"), CH("u"), CH("i"), CH("o"), CH("p")};
const Spec kLetters1[] = {CH("a"), CH("s"), CH("d"), CH("f"), CH("g"), CH("h"), CH("j"), CH("k"), CH("l"), CH("\xC3\xB1")};
const Spec kLetters2[] = {{"", Action::SHIFT, 3}, CH("z"), CH("x"), CH("c"), CH("v"), CH("b"), CH("n"), CH("m"),
                          {"", Action::BACKSPACE, 3}};
const Spec kLetters3[] = {{"123", Action::LAYER, 3}, CH(","), {" ", Action::SPACE, 8}, CH("."),
                          {"", Action::HIDE, 2}, {"", Action::SEND, 3}};

const Spec kSymbols0[] = {CH("1"), CH("2"), CH("3"), CH("4"), CH("5"), CH("6"), CH("7"), CH("8"), CH("9"), CH("0")};
const Spec kSymbols1[] = {CH("\xC3\xA1"), CH("\xC3\xA9"), CH("\xC3\xAD"), CH("\xC3\xB3"), CH("\xC3\xBA"),
                          CH("\xC3\xBC"), CH("\xC2\xBF"), CH("?"), CH("\xC2\xA1"), CH("!")};
const Spec kSymbols2[] = {{"#+=", Action::MORE, 3}, CH("-"), CH("/"), CH(":"), CH("("), CH(")"), CH("\""), CH("@"),
                          {"", Action::BACKSPACE, 3}};
const Spec kSymbols3[] = {{"ABC", Action::LAYER, 3}, CH(","), {" ", Action::SPACE, 8}, CH("."),
                          {"", Action::HIDE, 2}, {"", Action::SEND, 3}};

const Spec kExtra0[] = {CH("#"), CH("$"), CH("%"), CH("&"), CH("*"), CH("_"), CH("+"), CH("="), CH("<"), CH(">")};
const Spec kExtra1[] = {CH("["), CH("]"), CH("{"), CH("}"), CH("|"), CH("\\"), CH("~"), CH("^"), CH("`"),
                        CH("â¬")};
const Spec kExtra2[] = {{"123", Action::MORE, 3}, CH("."), CH(","), CH(";"), CH("'"), CH(":"), CH("?"), CH("!"),
                        {"", Action::BACKSPACE, 3}};

#undef CH

struct Row {
    const Spec* specs;
    int         n;
};

template <size_t N>
constexpr Row row(const Spec (&a)[N]) { return Row{a, (int)N}; }

const Row kLetterRows[4] = {row(kLetters0), row(kLetters1), row(kLetters2), row(kLetters3)};
const Row kSymbolRows[4] = {row(kSymbols0), row(kSymbols1), row(kSymbols2), row(kSymbols3)};
const Row kExtraRows[4] = {row(kExtra0), row(kExtra1), row(kExtra2), row(kSymbols3)};

}  // namespace

void Layout::setOrigin(int16_t y) {
    originY_ = y;
    build();
}

void Layout::setLayer(Layer l) {
    layer_ = l;
    build();
}

void Layout::build() {
    const Row* rows = layer_ == Layer::LETTERS ? kLetterRows : layer_ == Layer::SYMBOLS ? kSymbolRows : kExtraRows;
    count_ = 0;
    for (int r = 0; r < 4; r++) {
        int half = 0;
        const int16_t y = (int16_t)(originY_ + kTopPad + r * kRowH);
        for (int i = 0; i < rows[r].n && count_ < kMaxKeys; i++) {
            const Spec& s = rows[r].specs[i];
            const int16_t x0 = (int16_t)(half * kUnitPx / 2);
            half += s.halfUnits;
            const int16_t x1 = (int16_t)(half * kUnitPx / 2);
            keys_[count_++] = Key{(int16_t)(x0 + 2), (int16_t)(y + 1), (int16_t)(x1 - x0 - 4),
                                  (int16_t)(kRowH - 3), s.action, s.label};
        }
    }
}

int Layout::hit(int16_t x, int16_t y) const {
    /* Se busca por celda completa (sin los huecos entre teclas): un toque
     * en el borde cuenta para la tecla mas cercana de esa fila. */
    if (y < originY_ + kTopPad || y >= originY_ + kHeight) return -1;
    for (int i = 0; i < count_; i++) {
        const Key& k = keys_[i];
        if (y >= k.y - 2 && y < k.y + k.h + 2 && x >= k.x - 2 && x < k.x + k.w + 2) return i;
    }
    return -1;
}

Action Layout::press(int idx, char* out, size_t cap, uint32_t nowMs) {
    if (cap) out[0] = '\0';
    if (idx < 0 || idx >= count_) return Action::NONE;
    const Key& k = keys_[idx];
    switch (k.action) {
        case Action::CHAR:
            if (shift_ != Shift::OFF) text::upperCase(k.label, out, cap);
            else if (strlen(k.label) < cap) memcpy(out, k.label, strlen(k.label) + 1);
            if (shift_ == Shift::ONCE) shift_ = Shift::OFF;
            break;
        case Action::SPACE:
            if (cap > 1) { out[0] = ' '; out[1] = '\0'; }
            break;
        case Action::SHIFT:
            if (shift_ == Shift::LOCK) {
                shift_ = Shift::OFF;
            } else if (shift_ == Shift::ONCE && shiftTapped_ && nowMs - lastShiftMs_ <= kDoubleTapMs) {
                shift_ = Shift::LOCK;
            } else {
                shift_ = shift_ == Shift::OFF ? Shift::ONCE : Shift::OFF;
            }
            shiftTapped_ = true;
            lastShiftMs_ = nowMs;
            return k.action;
        case Action::LAYER:
            setLayer(layer_ == Layer::LETTERS ? Layer::SYMBOLS : Layer::LETTERS);
            break;
        case Action::MORE:
            setLayer(layer_ == Layer::EXTRA ? Layer::SYMBOLS : Layer::EXTRA);
            break;
        default:
            break;
    }
    shiftTapped_ = false;
    return k.action;
}

void Layout::labelFor(int idx, char* out, size_t cap) const {
    if (cap) out[0] = '\0';
    if (idx < 0 || idx >= count_) return;
    const Key& k = keys_[idx];
    if (k.action == Action::CHAR && shift_ != Shift::OFF) {
        text::upperCase(k.label, out, cap);
    } else if (strlen(k.label) < cap) {
        memcpy(out, k.label, strlen(k.label) + 1);
    }
}

bool apoyar(const Layout& k, int16_t x, int16_t y, uint32_t now, int& tecla, uint32_t& repetirEn) {
    tecla = k.hit(x, y);
    if (tecla < 0 || k.key(tecla).action != Action::BACKSPACE) return false;
    repetirEn = now + kRepetirPrimeroMs;
    return true;
}

bool deslizar(const Layout& k, int16_t x, int16_t y, int& tecla) {
    if (tecla < 0 || k.key(tecla).action == Action::BACKSPACE) return false;
    const int n = k.hit(x, y);
    if (n < 0 || n == tecla || k.key(n).action == Action::BACKSPACE) return false;
    tecla = n;
    return true;
}

bool repetir(const Layout& k, uint32_t now, int tecla, uint32_t& repetirEn) {
    if (tecla < 0 || k.key(tecla).action != Action::BACKSPACE || (int32_t)(now - repetirEn) < 0) return false;
    repetirEn = now + kRepetirMs;
    return true;
}

Action levantar(Layout& k, int tecla, char* out, size_t cap, uint32_t now) {
    if (tecla < 0 || k.key(tecla).action == Action::BACKSPACE) return Action::NONE;
    return k.press(tecla, out, cap, now);
}

}  // namespace kb
