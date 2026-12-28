#include <Arduino.h>
#include <stdio.h>
#include <string.h>

#include "../../voice.h"
#include "../app/Clock.h"
#include "../app/Tiempo.h"
#include "../chat/Conversation.h"
#include "../chat/Utf8Text.h"
#include "../display/Theme.h"
#include "../llm/LlmTask.h"
#include "../storage/Prefs.h"
#include "Draw.h"
#include "Screens.h"

/*
 * Chat de voz al estilo WhatsApp (pestana "Chat"):
 *
 *   ┌──────────────────────────────────────┐
 *   │ (o) Jarvis                       (mic)│  cabecera: estado del microfono
 *   │          [mensaje del sistema]       │
 *   │                    ┌──────────────┐  │  burbuja verde = tu mensaje
 *   │                    │ Once upon a  │  │  (PC = llego por serie)
 *   │                    └─────── 12:03 ✓✓┘│
 *   │ ┌────────────────────────┐           │  burbuja blanca = el modelo
 *   │ │ time there was a cat...│           │
 *   │ └─────── 18.4 tok/s 12:03┘           │
 *   │ ( Mensaje                       ) (>)│  barra de escribir: tocarla abre
 *   └──────────────────────────────────────┘  el teclado (que la empuja arriba)
 *
 * El historial se dibuja desde abajo hacia arriba; arrastrar el dedo por el
 * chat lo desplaza. La cabecera y la barra se pintan despues y tapan lo que
 * sobresalga (no hace falta recortar).
 */

namespace {

constexpr int16_t W = SCREEN_W, H = SCREEN_H;
constexpr int16_t INPUT_H = 32;
constexpr int16_t kLineH = 10;
constexpr int16_t kPadX = 6, kPadTop = 5, kPadBottom = 3, kMetaRowH = 8;
constexpr int16_t kBubbleMaxW = 240;
constexpr int     kCols = (kBubbleMaxW - 2 * kPadX) / 6;   /* 38 caracteres */
constexpr int     kChipCols = 46;
constexpr int     kMaxLines = 80;
constexpr int16_t kPillX = 5, kPillW = 268;
constexpr int16_t kSendCx = 297;
constexpr int16_t kMicCx = 298;
constexpr uint32_t kBlinkMs = 500, kDotsMs = 350;
constexpr uint32_t kRepeatDelayMs = 450, kRepeatMs = 70;

struct Bubble {
    char       glyph[chat::kMaxText];
    size_t     n;
    text::Line line[kMaxLines];
    int        lines;
    int16_t    w, h;
    bool       typing, metaInline;
    char       meta[24];
    int16_t    metaW;
};

Bubble  s_b;                        /* ~1,5 KB: estatico, fuera de la pila */
int16_t s_heights[chat::kCapacity];

const char* origenTag(chat::Origin o) {
    switch (o) {
        case chat::Origin::VOICE: return "VOZ";
        case chat::Origin::SERIAL_PORT: return "PC";
        case chat::Origin::WEB: return "WEB";
        default: return nullptr;
    }
}

int16_t trimmedWidth(const Bubble& b, int i) {
    int len = b.line[i].len;
    while (len > 0 && b.glyph[b.line[i].start + len - 1] == ' ') len--;
    return (int16_t)(len * 6);
}

void layoutBubble(const chat::Message& m, Bubble& b) {
    const bool sys = m.author == chat::Author::SYSTEM;
    const int cols = sys ? kChipCols : kCols;
    b.n = text::toGlyphs(m.text, b.glyph, sizeof b.glyph);
    const int total = text::wrap(b.glyph, b.n, cols, b.line, kMaxLines);
    b.lines = total < kMaxLines ? total : kMaxLines;
    b.typing = m.author == chat::Author::BOT && m.len == 0 && !m.done;
    b.meta[0] = '\0';
    b.metaW = 0;
    b.metaInline = false;

    int16_t textW = 0;
    for (int i = 0; i < b.lines; i++) {
        const int16_t w = trimmedWidth(b, i);
        if (w > textW) textW = w;
    }
    if (sys) {
        b.w = (int16_t)(textW + 12);
        b.h = (int16_t)(b.lines * kLineH + 6);
        return;
    }
    if (b.typing) {
        b.w = 44;
        b.h = 20;
        return;
    }
    char hhmm[6];
    appClock::format(m.minute, hhmm);
    const bool stats = m.author == chat::Author::BOT && m.done && prefs::get().showStats;
    if (stats && m.via == chat::Via::LLM)
        snprintf(b.meta, sizeof b.meta, "LLM %d%% %.1fs  %s", (int)(m.confidence * 100 + 0.5f), m.ms / 1000.0f, hhmm);
    else if (stats && m.via == chat::Via::RULES)
        snprintf(b.meta, sizeof b.meta, "reglas  %s", hhmm);
    else if (stats && m.tokens > 0)
        snprintf(b.meta, sizeof b.meta, "%.1fs  %s", m.ms / 1000.0f, hhmm);
    else
        snprintf(b.meta, sizeof b.meta, "%s", hhmm);
    b.metaW = draw::tinyWidth(b.meta);
    if (m.author == chat::Author::USER) b.metaW += 12;                         /* doble check */
    if (const char* tag = origenTag(m.origin)) b.metaW += draw::tinyWidth(tag) + 4;

    const int16_t lastW = b.lines ? trimmedWidth(b, b.lines - 1) : 0;
    b.metaInline = b.lines > 0 && lastW + 8 + b.metaW <= cols * 6;
    int16_t inner = b.metaInline ? (int16_t)(lastW + 8 + b.metaW) : b.metaW;
    if (textW > inner) inner = textW;
    b.w = (int16_t)(inner + 2 * kPadX);
    b.h = (int16_t)(kPadTop + b.lines * kLineH + (b.metaInline ? 0 : kMetaRowH) + kPadBottom);
}

int16_t gapBefore(const chat::Log& log, int i) {
    if (i == 0) return 0;
    return log.at(i - 1).author != log.at(i).author ? 8 : 3;
}

void drawBubble(Frame& f, const chat::Message& m, const Bubble& b, int16_t y, bool tail, uint32_t now) {
    if (m.author == chat::Author::SYSTEM) {
        const int16_t x = (W - b.w) / 2;
        f.fillRoundRect(x, y, b.w, b.h, 4, theme::CHIP);
        for (int i = 0; i < b.lines; i++) {
            const int16_t lw = trimmedWidth(b, i);
            draw::glyphs(f, (int16_t)(x + (b.w - lw) / 2), (int16_t)(y + 3 + i * kLineH),
                         b.glyph + b.line[i].start, (size_t)(lw / 6), theme::CHIP_TEXT);
        }
        return;
    }
    const bool user = m.author == chat::Author::USER;
    const uint16_t color = user ? theme::BUBBLE_OUT : theme::BUBBLE_IN;
    const int16_t x = user ? (int16_t)(W - 8 - b.w) : 8;
    f.drawFastHLine(x + 4, y + b.h, b.w - 8, theme::SHADOW);
    f.fillRoundRect(x, y, b.w, b.h, 6, color);
    if (tail) {   /* pico en la esquina superior del primer mensaje de cada tanda */
        if (user) {
            f.fillRect(x + b.w - 6, y, 6, 6, color);
            f.fillTriangle(x + b.w - 1, y, x + b.w + 5, y, x + b.w - 1, y + 7, color);
        } else {
            f.fillRect(x, y, 6, 6, color);
            f.fillTriangle(x, y, x - 6, y, x, y + 7, color);
        }
    }
    if (b.typing) {
        const uint32_t active = (now / kDotsMs) % 3;
        for (uint32_t i = 0; i < 3; i++)
            f.fillCircle(x + 12 + i * 10, y + 10, i == active ? 3 : 2, i == active ? theme::META : theme::SHADOW);
        return;
    }
    for (int i = 0; i < b.lines; i++) {
        const char* g = b.glyph + b.line[i].start;
        size_t n = (size_t)(trimmedWidth(b, i) / 6);
        int16_t gx = x + kPadX;
        const int16_t gy = (int16_t)(y + kPadTop + i * kLineH);
        if (i == 0 && m.via != chat::Via::NONE && n > 0) {   /* el check / la cruz, en color */
            draw::glyphs(f, gx, gy, g, 1, m.failed ? theme::DANGER : theme::SEND);
            g++;
            n--;
            gx += 6;
        }
        draw::glyphs(f, gx, gy, g, n, theme::TEXT);
    }
    if (!m.done) return;   /* la hora y las estadisticas, al terminar */
    int16_t mx = (int16_t)(x + b.w - kPadX - b.metaW);
    const int16_t base = (int16_t)(y + b.h - 4);
    if (const char* tag = origenTag(m.origin)) {
        draw::tiny(f, mx, base, tag, theme::SERIAL_TAG);
        mx = (int16_t)(mx + draw::tinyWidth(tag) + 4);
    }
    draw::tiny(f, mx, base, b.meta, theme::META);
    if (user) draw::doubleTick(f, (int16_t)(mx + draw::tinyWidth(b.meta) + 3), base, theme::TICK_BLUE);
}

void drawWallpaper(Frame& f, int16_t top, int16_t bottom) {
    f.fillRect(0, top, W, bottom - top, theme::CHAT_BG);
    for (int16_t y = top + 9; y < bottom; y += 22)
        for (int16_t x = ((y / 22) % 2) ? 6 : 17; x < W; x += 22) {
            f.drawFastHLine(x - 1, y, 3, theme::CHAT_DOODLE);
            f.drawFastVLine(x, y - 1, 3, theme::CHAT_DOODLE);
        }
}

}  // namespace

/* ── estado ───────────────────────────────────────────────────────────── */

void ChatScreen::enter(uint32_t) {
    dirty_ = true;
    seenRevision_ = 0xFFFFFFFF;
    autoCap();
}

int16_t ChatScreen::chatBottom() const { return (int16_t)(H - INPUT_H - (kbOpen_ ? kb::kHeight : TAB_H)); }

void ChatScreen::setKeyboard(bool open) {
    if (open == kbOpen_) return;
    kbOpen_ = open;
    pressed_ = -1;
    if (open) autoCap();
    dirty_ = true;
}

void ChatScreen::autoCap() {
    if (!prefs::get().autoCap || kb_.shift() == kb::Shift::LOCK || kb_.layer() != kb::Layer::LETTERS) return;
    const bool sentenceStart =
        inputLen_ == 0 || (inputLen_ >= 2 && input_[inputLen_ - 1] == ' ' && strchr(".!?", input_[inputLen_ - 2]));
    if (sentenceStart) kb_.setShift(kb::Shift::ONCE);
}

void ChatScreen::insert(const char* utf8) {
    const size_t len = strlen(utf8);
    if (len == 0 || inputLen_ + len > kMaxInput) return;
    memcpy(input_ + inputLen_, utf8, len + 1);
    inputLen_ += len;
    autoCap();
    dirty_ = true;
}

void ChatScreen::backspace() {
    inputLen_ = text::popCodepoint(input_, inputLen_);
    autoCap();
    dirty_ = true;
}

void ChatScreen::send() {
    if (inputLen_ == 0 || conversation::generating()) return;
    if (conversation::submit(input_, chat::Origin::TOUCH)) {
        inputLen_ = 0;
        input_[0] = '\0';
        scroll_ = 0;
        setKeyboard(false);   /* la respuesta necesita la pantalla entera */
        autoCap();
    }
    dirty_ = true;
}

void ChatScreen::update(uint32_t) {}

bool ChatScreen::needsRender(uint32_t now) {
    if (conversation::log().revision() != seenRevision_) dirty_ = true;
    const uint8_t vs = (uint8_t)Voice::state();
    if (vs != voiceState_) {
        voiceState_ = vs;
        dirty_ = true;
    }
    if (vs == VS_LISTENING || vs == VS_RECORDING) {   /* micro parpadeando */
        const uint32_t ph = now / 300;
        if (ph != micPhase_) {
            micPhase_ = ph;
            dirty_ = true;
        }
    }
    uint32_t ph = kbOpen_ ? now / kBlinkMs : 0;
    if (conversation::generating()) ph = ph * 131 + now / kDotsMs;
    if (ph != phase_) {
        phase_ = ph;
        dirty_ = true;
    }
    return dirty_;
}

/* ── tactil ───────────────────────────────────────────────────────────── */

void ChatScreen::onDown(int16_t x, int16_t y, uint32_t now) {
    if (kbOpen_ && y >= kb_.origin()) {
        pressed_ = kb_.hit(x, y);
        if (pressed_ >= 0 && kb_.key(pressed_).action == kb::Action::BACKSPACE) {
            backspace();
            repeatAt_ = now + kRepeatDelayMs;
        }
        dirty_ = true;
        return;
    }
    const int16_t top = chatBottom();
    if (y >= top && y < top + INPUT_H && x >= kPillX + kPillW) {
        sendPressed_ = true;
        dirty_ = true;
    }
}

void ChatScreen::onMove(int16_t x, int16_t y, uint32_t) {
    /* deslizar el dedo corrige la tecla antes de soltar (menos con el borrado) */
    if (!kbOpen_ || pressed_ < 0 || kb_.key(pressed_).action == kb::Action::BACKSPACE) return;
    const int k = kb_.hit(x, y);
    if (k >= 0 && k != pressed_ && kb_.key(k).action != kb::Action::BACKSPACE) {
        pressed_ = k;
        dirty_ = true;
    }
}

void ChatScreen::onHold(uint32_t now) {
    if (pressed_ < 0 || kb_.key(pressed_).action != kb::Action::BACKSPACE || !vencido(now, repeatAt_)) return;
    backspace();
    repeatAt_ = now + kRepeatMs;
}

void ChatScreen::onTap(int16_t x, int16_t y, uint32_t now) {
    dirty_ = true;
    if (kbOpen_ && y >= kb_.origin()) {
        if (pressed_ < 0 || kb_.key(pressed_).action == kb::Action::BACKSPACE) return;
        char out[8];
        switch (kb_.press(pressed_, out, sizeof out, now)) {
            case kb::Action::CHAR:
            case kb::Action::SPACE: insert(out); break;
            case kb::Action::SEND: send(); break;
            case kb::Action::HIDE: setKeyboard(false); break;
            default: break;
        }
        return;
    }
    if (y < HEADER_H) {
        if (x >= W - 44 && Voice::state() != VS_OFF) Voice::listenNow();
        return;
    }
    const int16_t top = chatBottom();
    if (y >= top && y < top + INPUT_H) {
        if (x < kPillX + kPillW) setKeyboard(true);
        else if (conversation::generating()) conversation::cancel();
        else send();
        return;
    }
    if (scrollButtonHit(x, y)) {
        scroll_ = 0;
        return;
    }
    if (kbOpen_) setKeyboard(false);
}

void ChatScreen::onRelease() {
    pressed_ = -1;
    sendPressed_ = false;
    dirty_ = true;
}

bool ChatScreen::canDrag(int16_t, int16_t y) const { return y >= HEADER_H && y < chatBottom(); }

void ChatScreen::onDrag(int16_t dy) {
    scroll_ += dy;   /* dedo hacia abajo = ver mensajes anteriores */
    if (scroll_ < 0) scroll_ = 0;
    if (scroll_ > maxScroll_) scroll_ = maxScroll_;
    dirty_ = true;
}

bool ChatScreen::scrollButtonHit(int16_t x, int16_t y) const {
    if (scroll_ <= 20) return false;
    const int16_t cx = W - 22, cy = (int16_t)(chatBottom() - 18);
    return abs(x - cx) <= 16 && abs(y - cy) <= 16;
}

/* ── dibujo ───────────────────────────────────────────────────────────── */

void ChatScreen::render(Frame& f, uint32_t now) {
    seenRevision_ = conversation::log().revision();
    renderMessages(f, now);
    renderHeader(f, now);
    renderInput(f, now);
    if (kbOpen_) renderKeyboard(f);
    dirty_ = false;
}

void ChatScreen::renderMessages(Frame& f, uint32_t now) {
    const chat::Log& log = conversation::log();
    const int16_t top = HEADER_H, bottom = chatBottom();
    drawWallpaper(f, top, bottom);

    int32_t total = 12;
    for (int i = 0; i < log.count(); i++) {
        layoutBubble(log.at(i), s_b);
        s_heights[i] = s_b.h;
        total += s_b.h + gapBefore(log, i);
    }
    if (scroll_ > 0) scroll_ += total - lastTotalH_;   /* leyendo arriba: que no se mueva */
    lastTotalH_ = total;
    maxScroll_ = total > bottom - top ? total - (bottom - top) : 0;
    if (scroll_ > maxScroll_) scroll_ = maxScroll_;
    if (scroll_ < 0) scroll_ = 0;

    int32_t y = bottom - 6 + scroll_;
    for (int i = log.count() - 1; i >= 0 && y > top; i--) {
        y -= s_heights[i];
        if (y < bottom) {
            const chat::Message& m = log.at(i);
            layoutBubble(m, s_b);
            const bool tail = i == 0 || log.at(i - 1).author != m.author;
            drawBubble(f, m, s_b, (int16_t)y, tail, now);
        }
        y -= gapBefore(log, i);
    }

    if (scroll_ > 20) {   /* boton "ir al final" */
        const int16_t cx = W - 22, cy = (int16_t)(bottom - 18);
        f.fillCircle(cx, cy + 1, 12, theme::SHADOW);
        f.fillCircle(cx, cy, 12, theme::BUBBLE_IN);
        draw::chevronDown(f, cx, cy, theme::META);
    }
}

namespace {
/* Estado del asistente para la cabecera (y si el microfono esta "vivo"). */
const char* estadoVoz(bool& vivo) {
    vivo = false;
    if (conversation::generating()) return "pensando...";
    switch (Voice::state()) {
        case VS_IDLE: return Voice::offlineReady() ? "en l\xC3\xADnea \xC2\xB7 di \"Jarvis\"" : "en l\xC3\xADnea";
        case VS_LISTENING: vivo = true; return "te escucho...";
        case VS_RECORDING: vivo = true; return "grabando...";
        case VS_THINKING: return "transcribiendo (wit.ai)...";
        case VS_EXECUTING: return "pensando...";
        case VS_OK: return "hecho";
        case VS_ERROR: return "no te entend\xC3\xAD";
        default: return "sin WiFi o sin token de wit.ai";
    }
}
}  // namespace

void ChatScreen::renderHeader(Frame& f, uint32_t now) {
    f.fillRect(0, 0, W, HEADER_H, theme::HEADER);
    /* avatar: un robot sencillo */
    f.fillCircle(18, 17, 13, theme::AVATAR);
    f.drawFastVLine(18, 6, 4, theme::AVATAR_FG);
    f.fillCircle(18, 6, 1, theme::AVATAR_FG);
    f.fillRoundRect(10, 10, 17, 13, 3, theme::AVATAR_FG);
    f.fillRect(13, 14, 4, 4, theme::AVATAR);
    f.fillRect(20, 14, 4, 4, theme::AVATAR);
    f.drawFastHLine(14, 20, 9, theme::AVATAR);

    draw::text(f, 38, 3, "Jarvis", theme::HEADER_TEXT, 2);
    bool vivo;
    draw::text(f, 38, 22, estadoVoz(vivo), theme::HEADER_SUB, 1, 205);   /* sin pisar el icono QR */
    /* microfono: lo mismo que "Hablar ahora" de la web */
    const uint16_t bg = !vivo ? theme::SEND : ((now / 300) % 2 ? theme::DANGER : rgb565(0xC0, 0x30, 0x40));
    f.fillCircle(kMicCx, 17, 13, bg);
    draw::mic(f, kMicCx, 18, theme::HEADER_TEXT, bg);
}

void ChatScreen::renderInput(Frame& f, uint32_t now) {
    const int16_t y0 = chatBottom();
    f.fillRect(0, y0, W, INPUT_H, theme::INPUT_BAR);
    f.fillRoundRect(kPillX, y0 + 4, kPillW, 24, 12, theme::INPUT_FIELD);

    const int16_t tx = kPillX + 11, ty = y0 + 12;
    char g[kMaxInput + 1];
    const size_t n = text::toGlyphs(input_, g, sizeof g);
    const size_t maxCols = (kPillW - 24) / 6;
    const size_t start = n > maxCols ? n - maxCols : 0;
    if (n == 0) draw::text(f, tx, ty, "Escribe una orden...", theme::PLACEHOLDER);
    else draw::glyphs(f, tx, ty, g + start, n - start, theme::TEXT);
    if (kbOpen_ && (now / kBlinkMs) % 2 == 0) f.fillRect(tx + (int16_t)((n - start) * 6), ty - 2, 2, 12, theme::CURSOR);

    const int16_t cy = y0 + 16;
    f.fillCircle(kSendCx, cy, 13, sendPressed_ ? theme::HEADER : theme::SEND);
    if (conversation::generating()) f.fillRect(kSendCx - 4, cy - 4, 9, 9, theme::HEADER_TEXT);   /* parar */
    else draw::sendArrow(f, kSendCx + 1, cy, theme::HEADER_TEXT, sendPressed_ ? theme::HEADER : theme::SEND);
}

void ChatScreen::renderKeyboard(Frame& f) {
    const int16_t top = kb_.origin();
    f.fillRect(0, top, W, kb::kHeight, theme::KB_BG);
    char label[8], g[8];
    for (int i = 0; i < kb_.count(); i++) {
        const kb::Key& k = kb_.key(i);
        const bool special = k.action == kb::Action::SHIFT || k.action == kb::Action::BACKSPACE ||
                             k.action == kb::Action::LAYER || k.action == kb::Action::HIDE;
        uint16_t bg = special ? theme::KEY_SPECIAL : theme::KEY;
        if (k.action == kb::Action::SEND) bg = theme::SEND;
        if (i == pressed_) bg = theme::KEY_PRESSED;
        f.drawFastHLine(k.x + 2, k.y + k.h, k.w - 4, theme::KEY_SHADOW);
        f.fillRoundRect(k.x, k.y, k.w, k.h, 4, bg);
        const int16_t cx = k.x + k.w / 2, cy = k.y + k.h / 2;
        switch (k.action) {
            case kb::Action::CHAR: {
                kb_.labelFor(i, label, sizeof label);
                const size_t n = text::toGlyphs(label, g, sizeof g);
                draw::glyphs(f, (int16_t)(cx - n * 6 + 1), cy - 7, g, n, theme::KEY_TEXT, 2);
                break;
            }
            case kb::Action::SHIFT:
                draw::shiftArrow(f, cx, cy, theme::KEY_TEXT, kb_.shift() != kb::Shift::OFF,
                                 kb_.shift() == kb::Shift::LOCK);
                break;
            case kb::Action::BACKSPACE: draw::backspace(f, cx, cy, theme::KEY_TEXT, bg); break;
            case kb::Action::LAYER: draw::textCentered(f, cx, cy - 3, k.label, theme::KEY_TEXT); break;
            case kb::Action::SPACE: draw::textCentered(f, cx, cy - 3, "espacio", theme::META); break;
            case kb::Action::HIDE: draw::chevronDown(f, cx, cy, theme::KEY_TEXT); break;
            case kb::Action::SEND: draw::sendArrow(f, cx + 1, cy, theme::HEADER_TEXT, bg); break;
            default: break;
        }
    }
    /* globo con la letra ampliada sobre la tecla pulsada (el dedo la tapa) */
    if (pressed_ >= 0 && kb_.key(pressed_).action == kb::Action::CHAR) {
        const kb::Key& k = kb_.key(pressed_);
        int16_t px = k.x + k.w / 2 - 18;
        if (px < 2) px = 2;
        if (px > W - 38) px = W - 38;
        const int16_t py = k.y - 44;
        f.fillRoundRect(px, py, 36, 42, 6, theme::KEY);
        f.drawRoundRect(px, py, 36, 42, 6, theme::KEY_SHADOW);
        kb_.labelFor(pressed_, label, sizeof label);
        const size_t n = text::toGlyphs(label, g, sizeof g);
        draw::glyphs(f, (int16_t)(px + 18 - n * 9 + 1), py + 9, g, n, theme::KEY_TEXT, 3);
    }
}
