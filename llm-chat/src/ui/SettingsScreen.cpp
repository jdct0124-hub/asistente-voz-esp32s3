#include <Arduino.h>
#include <esp_heap_caps.h>
#include <stdio.h>

#include "../app/Clock.h"
#include "../chat/Conversation.h"
#include "../display/Theme.h"
#include "../llm/LlmTask.h"
#include "../storage/Settings.h"
#include "Draw.h"
#include "Screens.h"

/*
 * AJUSTES: lista desplazable (arrastra el dedo). Los cambios se aplican al
 * momento (la siguiente respuesta ya los usa) y se guardan en NVS al salir.
 * Los botones -/+ repiten si se mantienen pulsados. "Borrar chat" y
 * "Valores por defecto" piden un segundo toque para confirmar.
 */

namespace {

constexpr int16_t W = SCREEN_W, H = SCREEN_H;
constexpr int16_t kRowH = 30, kSectionH = 22;
constexpr int16_t kMinusCx = 224, kPlusCx = 294, kValueCx = 259;
constexpr uint32_t kRepeatDelayMs = 450, kRepeatMs = 110, kArmMs = 3000, kInfoMs = 1000;

enum class Kind : uint8_t { SECTION, STEPPER, TOGGLE, ACTION, INFO };
enum class Id : uint8_t {
    SEC_MODEL, TEMP, TOPP, TOKENS, STATS,
    SEC_CHAT, AUTOCAP, ECHO, HOUR, MINUTE, CLEAR,
    SEC_SYS, CALIB, DEFAULTS, INFO_MODEL, INFO_SPEED, INFO_MEM, INFO_FW
};

struct Row {
    Id          id;
    Kind        kind;
    const char* label;
};

const Row kRows[] = {
    {Id::SEC_MODEL, Kind::SECTION, "MODELO"},
    {Id::TEMP, Kind::STEPPER, "Temperatura"},
    {Id::TOPP, Kind::STEPPER, "Top-p"},
    {Id::TOKENS, Kind::STEPPER, "M\xC3\xA1x. tokens"},
    {Id::STATS, Kind::TOGGLE, "Mostrar velocidad"},
    {Id::SEC_CHAT, Kind::SECTION, "CHAT"},
    {Id::AUTOCAP, Kind::TOGGLE, "May\xC3\xBAscula autom\xC3\xA1tica"},
    {Id::ECHO, Kind::TOGGLE, "Copiar chat por serie"},
    {Id::HOUR, Kind::STEPPER, "Hora"},
    {Id::MINUTE, Kind::STEPPER, "Minutos"},
    {Id::CLEAR, Kind::ACTION, "Borrar chat"},
    {Id::SEC_SYS, Kind::SECTION, "SISTEMA"},
    {Id::CALIB, Kind::ACTION, "Calibrar t\xC3\xA1" "ctil"},
    {Id::DEFAULTS, Kind::ACTION, "Valores por defecto"},
    {Id::INFO_MODEL, Kind::INFO, "Modelo"},
    {Id::INFO_SPEED, Kind::INFO, "\xC3\x9Altima velocidad"},
    {Id::INFO_MEM, Kind::INFO, "Memoria libre"},
    {Id::INFO_FW, Kind::INFO, "Firmware"},
};
constexpr int kRowCount = sizeof kRows / sizeof kRows[0];

int16_t rowHeight(int i) { return kRows[i].kind == Kind::SECTION ? kSectionH : kRowH; }

int32_t contentHeight() {
    int32_t h = 0;
    for (int i = 0; i < kRowCount; i++) h += rowHeight(i);
    return h + 8;
}

bool toggleValue(Id id) {
    const SettingsData& s = settings::get();
    switch (id) {
        case Id::STATS: return s.showStats;
        case Id::AUTOCAP: return s.autoCap;
        case Id::ECHO: return s.serialEcho;
        default: return false;
    }
}

void stepperValue(Id id, char* out, size_t cap) {
    const SettingsData& s = settings::get();
    const uint16_t now = appClock::minuteOfDay();
    switch (id) {
        case Id::TEMP: snprintf(out, cap, "%.1f", s.temperature); break;
        case Id::TOPP: snprintf(out, cap, "%.2f", s.topp); break;
        case Id::TOKENS: snprintf(out, cap, "%u", s.maxTokens); break;
        case Id::HOUR: snprintf(out, cap, "%02u", now / 60); break;
        case Id::MINUTE: snprintf(out, cap, "%02u", now % 60); break;
        default: out[0] = '\0';
    }
}

void infoValue(Id id, char* out, size_t cap) {
    const llmTask::Info& i = llmTask::info();
    switch (id) {
        case Id::INFO_MODEL:
            if (i.ok) snprintf(out, cap, "%s \xC2\xB7 %.2f M", i.name, i.params / 1e6f);
            else snprintf(out, cap, "ERROR: %s", i.error);
            break;
        case Id::INFO_SPEED: {
            const float t = llmTask::lastTokPerSec();
            if (t > 0) snprintf(out, cap, "%.1f tok/s", t);
            else snprintf(out, cap, "-");
            break;
        }
        case Id::INFO_MEM:
            snprintf(out, cap, "PSRAM %u KB \xC2\xB7 RAM %u KB",
                     (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024),
                     (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024));
            break;
        case Id::INFO_FW: snprintf(out, cap, "%s%s", FW_VERSION, i.dsp ? " \xC2\xB7 ESP-DSP" : ""); break;
        default: out[0] = '\0';
    }
}

}  // namespace

void SettingsScreen::enter(uint32_t now) {
    dirty_ = true;
    pressedRow_ = armedRow_ = -1;
    infoAt_ = now;
}

void SettingsScreen::leave() {
    if (settings::dirty() && !settings::save()) Serial.println(F("[ajustes] ERROR al guardar en NVS"));
}

bool SettingsScreen::needsRender(uint32_t now) {
    if (armedRow_ >= 0 && now > armedUntil_) {
        armedRow_ = -1;
        dirty_ = true;
    }
    if (now - infoAt_ >= kInfoMs) {   /* reloj, memoria y velocidad */
        infoAt_ = now;
        dirty_ = true;
    }
    return dirty_;
}

int SettingsScreen::rowAt(int16_t y) const {
    if (y < HEADER_H) return -1;
    int32_t top = HEADER_H - scroll_;
    for (int i = 0; i < kRowCount; i++) {
        const int16_t h = rowHeight(i);
        if (y >= top && y < top + h) return i;
        top += h;
    }
    return -1;
}

void SettingsScreen::step(int row, int dir) {
    SettingsData s = settings::get();
    switch (kRows[row].id) {
        case Id::TEMP: s.temperature = stepTemperature(s.temperature, dir); break;
        case Id::TOPP: s.topp = stepTopp(s.topp, dir); break;
        case Id::TOKENS: s.maxTokens = stepMaxTokens(s.maxTokens, dir); break;
        case Id::HOUR: appClock::addMinutes(60 * dir); break;
        case Id::MINUTE: appClock::addMinutes(dir); break;
        default: return;
    }
    settings::set(s);
    dirty_ = true;
}

void SettingsScreen::action(int row, uint32_t now) {
    const Id id = kRows[row].id;
    SettingsData s = settings::get();
    switch (id) {
        case Id::STATS: s.showStats = !s.showStats; settings::set(s); break;
        case Id::AUTOCAP: s.autoCap = !s.autoCap; settings::set(s); break;
        case Id::ECHO: s.serialEcho = !s.serialEcho; settings::set(s); break;
        case Id::CALIB: ui::go(ScreenId::CALIB); return;
        case Id::CLEAR:
        case Id::DEFAULTS:
            if (armedRow_ != row) {
                armedRow_ = row;
                armedUntil_ = now + kArmMs;
                break;
            }
            armedRow_ = -1;
            if (id == Id::CLEAR) conversation::clear();
            else settings::resetDefaults();
            break;
        default: break;
    }
    dirty_ = true;
}

void SettingsScreen::onDown(int16_t x, int16_t y, uint32_t now) {
    pressedRow_ = rowAt(y);
    pressedDir_ = 0;
    if (pressedRow_ >= 0 && kRows[pressedRow_].kind == Kind::STEPPER) {
        if (abs(x - kMinusCx) <= 16) pressedDir_ = -1;
        else if (abs(x - kPlusCx) <= 16) pressedDir_ = 1;
        if (pressedDir_) {
            step(pressedRow_, pressedDir_);
            repeatAt_ = now + kRepeatDelayMs;
        }
    }
    dirty_ = true;
}

void SettingsScreen::onHold(uint32_t now) {
    if (pressedRow_ < 0 || !pressedDir_ || now < repeatAt_) return;
    step(pressedRow_, pressedDir_);
    repeatAt_ = now + kRepeatMs;
}

void SettingsScreen::onTap(int16_t x, int16_t y, uint32_t now) {
    if (y < HEADER_H) {
        if (x < 140) ui::go(ScreenId::CHAT);
        return;
    }
    const int row = rowAt(y);
    if (row < 0 || row != pressedRow_) return;
    const Kind k = kRows[row].kind;
    if (k == Kind::TOGGLE || k == Kind::ACTION) action(row, now);
}

void SettingsScreen::onRelease() {
    pressedRow_ = -1;
    pressedDir_ = 0;
    dirty_ = true;
}

bool SettingsScreen::canDrag(int16_t, int16_t y) const { return y >= HEADER_H; }

void SettingsScreen::onDrag(int16_t dy) {
    scroll_ -= dy;   /* dedo hacia arriba = bajar en la lista */
    if (scroll_ < 0) scroll_ = 0;
    if (scroll_ > maxScroll_) scroll_ = maxScroll_;
    pressedDir_ = 0;
    dirty_ = true;
}

void SettingsScreen::render(Frame& f, uint32_t) {
    f.fillRect(0, HEADER_H, W, H - HEADER_H, theme::PAGE);
    const int32_t total = contentHeight();
    maxScroll_ = total > H - HEADER_H ? total - (H - HEADER_H) : 0;
    if (scroll_ > maxScroll_) scroll_ = maxScroll_;

    int32_t top = HEADER_H - scroll_;
    char value[48];
    for (int i = 0; i < kRowCount; i++) {
        const int16_t h = rowHeight(i);
        const Row& r = kRows[i];
        if (top + h > HEADER_H && top < H) {
            const int16_t y = (int16_t)top;
            const bool pressed = i == pressedRow_;
            switch (r.kind) {
                case Kind::SECTION:
                    draw::text(f, 12, y + 10, r.label, theme::SECTION);
                    break;
                case Kind::STEPPER:
                    draw::text(f, 12, y + 11, r.label, theme::TEXT);
                    draw::roundButton(f, kMinusCx, y + 15, '-', pressed && pressedDir_ < 0);
                    draw::roundButton(f, kPlusCx, y + 15, '+', pressed && pressedDir_ > 0);
                    stepperValue(r.id, value, sizeof value);
                    draw::textCentered(f, kValueCx, y + 11, value, theme::VALUE);
                    break;
                case Kind::TOGGLE:
                    draw::text(f, 12, y + 11, r.label, theme::TEXT);
                    draw::toggle(f, W - 48, y + 6, toggleValue(r.id));
                    break;
                case Kind::ACTION: {
                    if (pressed) f.fillRect(0, y, W, h, theme::DIVIDER);
                    const bool danger = r.id == Id::CLEAR || r.id == Id::DEFAULTS;
                    const char* label = r.label;
                    if (armedRow_ == i) label = "\xC2\xBFSeguro? Toca otra vez";
                    draw::text(f, 12, y + 11, label, danger ? theme::DANGER : theme::TEXT);
                    break;
                }
                case Kind::INFO:
                    draw::text(f, 12, y + 11, r.label, theme::META);
                    infoValue(r.id, value, sizeof value);
                    draw::text(f, (int16_t)(W - 12 - draw::textWidth(value)), y + 11, value, theme::VALUE);
                    break;
            }
            if (r.kind != Kind::SECTION) f.drawFastHLine(12, y + h - 1, W - 24, theme::DIVIDER);
        }
        top += h;
    }

    f.fillRect(0, 0, W, HEADER_H, theme::HEADER);
    draw::backArrow(f, 16, 17, theme::HEADER_TEXT);
    draw::text(f, 36, 10, "Ajustes", theme::HEADER_TEXT, 2);
    dirty_ = false;
}
