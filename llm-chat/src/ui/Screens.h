/*
 * Screens.h — Las tres pantallas. Medidas en pixeles, apaisado 320x240.
 */
#ifndef UI_SCREENS_H
#define UI_SCREENS_H

#include "../config/Config.h"
#include "../display/TouchCalib.h"
#include "KeyboardLayout.h"
#include "Ui.h"

constexpr int16_t HEADER_H = 34;

/* ── CHAT: cabecera, burbujas, barra de escribir y teclado ── */
class ChatScreen : public Screen {
public:
    void enter(uint32_t now) override;
    void update(uint32_t now) override;
    bool needsRender(uint32_t now) override;
    void render(Frame& f, uint32_t now) override;
    void onDown(int16_t x, int16_t y, uint32_t now) override;
    void onMove(int16_t x, int16_t y, uint32_t now) override;
    void onHold(uint32_t now) override;
    void onTap(int16_t x, int16_t y, uint32_t now) override;
    void onRelease() override;
    bool canDrag(int16_t x, int16_t y) const override;
    void onDrag(int16_t dy) override;

    void setKeyboard(bool open);
    void insert(const char* utf8);

private:
    static constexpr size_t kMaxInput = 200;
    int16_t chatBottom() const;
    void    renderMessages(Frame& f, uint32_t now);
    void    renderHeader(Frame& f, uint32_t now);
    void    renderInput(Frame& f, uint32_t now);
    void    renderKeyboard(Frame& f);
    void    backspace();
    void    send();
    void    autoCap();
    bool    scrollButtonHit(int16_t x, int16_t y) const;

    kb::Layout kb_{SCREEN_H - kb::kHeight};
    bool     kbOpen_ = false;
    int      pressed_ = -1;          /* tecla bajo el dedo */
    bool     sendPressed_ = false;
    char     input_[kMaxInput + 1] = {};
    size_t   inputLen_ = 0;
    int32_t  scroll_ = 0;            /* px desde el fondo; 0 = siguiendo lo ultimo */
    int32_t  maxScroll_ = 0;
    int32_t  lastTotalH_ = 0;        /* para no mover la vista si se lee mas arriba */
    uint32_t seenRevision_ = 0xFFFFFFFF;
    bool     dirty_ = true;
    uint32_t phase_ = 0;             /* animaciones: cursor y puntos */
    uint32_t repeatAt_ = 0;          /* auto-repeticion del borrado */
};

/* ── AJUSTES: lista desplazable ── */
class SettingsScreen : public Screen {
public:
    void enter(uint32_t now) override;
    void leave() override;
    bool needsRender(uint32_t now) override;
    void render(Frame& f, uint32_t now) override;
    void onDown(int16_t x, int16_t y, uint32_t now) override;
    void onHold(uint32_t now) override;
    void onTap(int16_t x, int16_t y, uint32_t now) override;
    void onRelease() override;
    bool canDrag(int16_t x, int16_t y) const override;
    void onDrag(int16_t dy) override;

private:
    int  rowAt(int16_t y) const;
    void step(int row, int dir);
    void action(int row, uint32_t now);

    int32_t  scroll_ = 0;
    int32_t  maxScroll_ = 0;
    bool     dirty_ = true;
    int      pressedRow_ = -1;
    int      pressedDir_ = 0;        /* -1 / +1 en un paso a paso */
    uint32_t repeatAt_ = 0;
    int      armedRow_ = -1;         /* acciones que piden un segundo toque */
    uint32_t armedUntil_ = 0;
    uint32_t infoAt_ = 0;
};

/* ── CALIBRAR TACTIL: 5 cruces + ajuste afin + prueba ── */
class CalibScreen : public Screen {
public:
    static constexpr uint8_t kPoints = 5;
    void enter(uint32_t now) override;
    void leave() override;
    void update(uint32_t now) override;
    bool needsRender(uint32_t) override { return dirty_; }
    void render(Frame& f, uint32_t now) override;
    bool rawTouch() const override { return phase_ == Phase::POINTS; }
    void onDown(int16_t x, int16_t y, uint32_t now) override;
    void onMove(int16_t x, int16_t y, uint32_t now) override { onDown(x, y, now); }
    void onTap(int16_t x, int16_t y, uint32_t now) override;

private:
    enum class Phase : uint8_t { NO_TOUCH, POINTS, TEST, ERROR };
    void startPoints(uint32_t now);
    void samplePoint(uint32_t now);
    void finishPoints(uint32_t now);

    Phase    phase_ = Phase::POINTS;
    uint8_t  idx_ = 0;
    RawPoint raw_[kPoints] = {};
    int32_t  sumX_ = 0, sumY_ = 0;
    uint8_t  count_ = 0, skip_ = 0;
    bool     reading_ = false;
    uint32_t blockUntil_ = 0, lastSample_ = 0;
    Affine   previous_{};
    bool     saved_ = false;
    float    residual_ = 0.0f;
    int16_t  dotX_ = -1, dotY_ = -1;
    bool     dirty_ = true;
};

#endif  // UI_SCREENS_H
