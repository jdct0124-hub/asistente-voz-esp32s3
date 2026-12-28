#include "Ui.h"

#include <Arduino.h>
#include <stdlib.h>

#include "../config/Config.h"
#include "../display/Touch.h"
#include "Screens.h"

namespace ui {

namespace {

constexpr int16_t kDragStartPx = 10;   /* menos que esto es temblor del panel resistivo */

ChatScreen     s_chat;
SettingsScreen s_settings;
CalibScreen    s_calib;
Screen*  s_screen = &s_chat;
ScreenId s_id = ScreenId::CHAT;
bool     s_force = true;
uint32_t s_lastFrame = 0;

struct Gesture {
    bool    down = false;
    bool    dragging = false;
    bool    dragAllowed = false;
    int16_t startY = 0, lastX = 0, lastY = 0;
} s_g;

Screen* screenFor(ScreenId id) {
    switch (id) {
        case ScreenId::SETTINGS: return &s_settings;
        case ScreenId::CALIB: return &s_calib;
        default: return &s_chat;
    }
}

void handleTouch(uint32_t now) {
    touch::Event e;
    if (!touch::poll(e)) {
        if (s_g.down && !s_g.dragging) s_screen->onHold(now);
        return;
    }
    if (e.down) {
        if (!s_g.down) {
            s_g = Gesture{};
            s_g.down = true;
            s_g.startY = s_g.lastY = e.y;
            s_g.lastX = e.x;
            s_g.dragAllowed = s_screen->canDrag(e.x, e.y);
            s_screen->onDown(e.x, e.y, now);
            return;
        }
        if (s_g.dragAllowed && !s_g.dragging && abs(e.y - s_g.startY) >= kDragStartPx) {
            s_g.dragging = true;
            s_screen->onDrag((int16_t)(e.y - s_g.startY));
        } else if (s_g.dragging) {
            s_screen->onDrag((int16_t)(e.y - s_g.lastY));
        } else {
            s_screen->onMove(e.x, e.y, now);
            s_screen->onHold(now);
        }
        s_g.lastX = e.x;
        s_g.lastY = e.y;
        return;
    }
    if (e.tap) {
        if (!s_g.dragging) s_screen->onTap(s_g.lastX, s_g.lastY, now);
        s_screen->onRelease();
        s_g = Gesture{};
    }
}

}  // namespace

void begin() {
    s_screen->enter(millis());
    s_force = true;
}

void go(ScreenId id) {
    Screen* next = screenFor(id);
    if (next == s_screen) return;
    s_screen->leave();
    s_screen = next;
    s_id = id;
    s_g = Gesture{};
    s_screen->enter(millis());
    s_force = true;
}

ScreenId current() { return s_id; }

void requestRender() { s_force = true; }

void injectTap(int16_t x, int16_t y) {
    const uint32_t now = millis();
    Screen* target = s_screen;
    target->onDown(x, y, now);
    target->onTap(x, y, now);
    s_screen->onRelease();
    s_force = true;
}

void loop() {
    const uint32_t now = millis();
    if (!s_screen->rawTouch()) handleTouch(now);
    s_screen->update(now);
    if (now - s_lastFrame < UI_MIN_FRAME_MS) return;
    if (!s_force && !s_screen->needsRender(now)) return;
    Frame& f = frame();
    s_screen->render(f, now);
    f.present();
    s_force = false;
    s_lastFrame = now;
}

}  // namespace ui
