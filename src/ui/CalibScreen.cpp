#include <Arduino.h>
#include <stdio.h>

#include "../app/Tiempo.h"
#include "../display/Theme.h"
#include "../display/Touch.h"
#include "Draw.h"
#include "Screens.h"

/*
 * Calibracion del tactil (la misma del firmware del radar): 5 cruces
 * (4 esquinas + centro) y ajuste afin por minimos cuadrados. Cada punto
 * promedia hasta 16 lecturas con el dedo apoyado, descartando las 2
 * primeras (el panel resistivo aun se asienta). Despues, PRUEBA: el punto
 * dibujado debe caer bajo el dedo; solo entonces se GUARDA en NVS. Si se
 * sale sin guardar, se restaura la calibracion anterior.
 */

namespace {

constexpr int16_t W = SCREEN_W, H = SCREEN_H;
constexpr ScreenPoint kTargets[CalibScreen::kPoints] = {
    {30, 30}, {W - 31, 30}, {W - 31, H - 31}, {30, H - 31}, {W / 2, H / 2}};
constexpr uint8_t  kSkip = 2, kMaxSamples = 16, kMinSamples = 4;
constexpr uint32_t kSampleMs = 10, kBlockMs = 400;
constexpr float    kMaxResidualPx = 12.0f;

struct Btn {
    int16_t x, y, w, h;
    bool contains(int16_t px, int16_t py) const { return px >= x && px < x + w && py >= y && py < y + h; }
};
constexpr Btn kSave = {20, 192, 130, 38};
constexpr Btn kRetry = {170, 192, 130, 38};

void cross(Frame& f, const ScreenPoint& p, uint16_t color) {
    f.drawFastHLine(p.x - 12, p.y, 25, color);
    f.drawFastVLine(p.x, p.y - 12, 25, color);
    f.drawCircle(p.x, p.y, 7, color);
}

void button(Frame& f, const Btn& b, const char* label, bool primary) {
    f.fillRoundRect(b.x, b.y, b.w, b.h, 19, primary ? theme::SEND : theme::ROUND_BTN);
    draw::textCentered(f, b.x + b.w / 2, b.y + 12, label, primary ? theme::HEADER_TEXT : theme::TEXT, 2);
}

}  // namespace

void CalibScreen::enter(uint32_t now) {
    previous_ = touch::calibration();
    saved_ = false;
    if (!touch::available()) {
        phase_ = Phase::NO_TOUCH;
        blockUntil_ = now + 1500;
        dirty_ = true;
        return;
    }
    startPoints(now);
}

void CalibScreen::leave() {
    if (!saved_) touch::applyCalibration(previous_);
}

void CalibScreen::startPoints(uint32_t now) {
    phase_ = Phase::POINTS;
    idx_ = 0;
    sumX_ = sumY_ = 0;
    count_ = skip_ = 0;
    reading_ = false;
    blockUntil_ = now + kBlockMs;   /* ignora el toque que abrio esta pantalla */
    dirty_ = true;
}

void CalibScreen::update(uint32_t now) {
    if (phase_ == Phase::POINTS) samplePoint(now);
    else if (phase_ == Phase::NO_TOUCH && vencido(now, blockUntil_)) ui::go(ScreenId::SETTINGS);
    else if (phase_ == Phase::ERROR && vencido(now, blockUntil_)) startPoints(now);
}

void CalibScreen::samplePoint(uint32_t now) {
    if (!vencido(now, blockUntil_) || now - lastSample_ < kSampleMs) return;
    lastSample_ = now;
    int16_t rx, ry;
    if (touch::readRaw(rx, ry)) {
        if (skip_ < kSkip) { skip_++; return; }
        if (count_ < kMaxSamples) { sumX_ += rx; sumY_ += ry; count_++; }
        if (!reading_) { reading_ = true; dirty_ = true; }   /* cruz en amarillo: "te leo" */
        return;
    }
    if (count_ >= kMinSamples) {   /* se levanto el dedo: punto valido */
        raw_[idx_] = RawPoint{(int16_t)(sumX_ / count_), (int16_t)(sumY_ / count_)};
        Serial.printf("[calib] punto %u (%d,%d) -> raw (%d,%d) con %u muestras\n", idx_ + 1,
                      kTargets[idx_].x, kTargets[idx_].y, raw_[idx_].x, raw_[idx_].y, count_);
        idx_++;
        blockUntil_ = now + kBlockMs;
        if (idx_ == kPoints) finishPoints(now);
    }
    if (count_ > 0 || reading_) dirty_ = true;
    sumX_ = sumY_ = 0;
    count_ = skip_ = 0;
    reading_ = false;
}

void CalibScreen::finishPoints(uint32_t now) {
    Affine m;
    const bool solved = solveAffine(raw_, kTargets, kPoints, m);
    residual_ = solved ? maxResidualPx(m, raw_, kTargets, kPoints) : 999.0f;
    Serial.printf("[calib] a=%.5f b=%.5f c=%.2f d=%.5f e=%.5f f=%.2f  error max %.1f px\n", m.a, m.b, m.c,
                  m.d, m.e, m.f, residual_);
    if (!solved || !plausibleAffine(m) || residual_ > kMaxResidualPx || !touch::applyCalibration(m)) {
        phase_ = Phase::ERROR;
        blockUntil_ = now + 1500;
    } else {
        phase_ = Phase::TEST;
        dotX_ = dotY_ = -1;
    }
    dirty_ = true;
}

void CalibScreen::onDown(int16_t x, int16_t y, uint32_t) {
    if (phase_ != Phase::TEST || y >= kSave.y - 6) return;
    dotX_ = x;
    dotY_ = y;
    dirty_ = true;
}

void CalibScreen::onTap(int16_t x, int16_t y, uint32_t now) {
    if (phase_ != Phase::TEST) return;
    if (kSave.contains(x, y)) {
        saved_ = touch::saveCalibration();
        Serial.printf("[calib] %s\n", saved_ ? "guardada en NVS" : "ERROR al guardar");
        ui::go(ScreenId::SETTINGS);
    } else if (kRetry.contains(x, y)) {
        touch::applyCalibration(previous_);
        startPoints(now);
    }
}

void CalibScreen::render(Frame& f, uint32_t) {
    f.fillScreen(theme::PAGE);
    char msg[40];
    switch (phase_) {
        case Phase::NO_TOUCH:
            draw::textCentered(f, W / 2, 110, "No hay t\xC3\xA1" "ctil", theme::DANGER, 2);
            break;
        case Phase::ERROR:
            snprintf(msg, sizeof msg, "Error %.0f px: repite", residual_);
            draw::textCentered(f, W / 2, 110, msg, theme::DANGER, 2);
            break;
        case Phase::POINTS:
            draw::textCentered(f, W / 2, 64, "Pulsa el centro de cada cruz", theme::TEXT);
            draw::textCentered(f, W / 2, 76, "y mantenlo un momento", theme::META);
            snprintf(msg, sizeof msg, "Punto %u / %u", idx_ + 1, kPoints);
            draw::textCentered(f, W / 2, 150, msg, theme::SECTION, 2);
            cross(f, kTargets[idx_], reading_ ? theme::TICK_BLUE : theme::DANGER);
            break;
        case Phase::TEST:
            draw::textCentered(f, W / 2, 20, "PRUEBA: toca en cualquier sitio", theme::TEXT);
            draw::textCentered(f, W / 2, 32, "el punto debe quedar bajo tu dedo", theme::META);
            snprintf(msg, sizeof msg, "error de ajuste %.1f px", residual_);
            draw::textCentered(f, W / 2, 48, msg, theme::SECTION);
            if (dotX_ >= 0) f.fillCircle(dotX_, dotY_, 4, theme::DANGER);
            button(f, kSave, "GUARDAR", true);
            button(f, kRetry, "REPETIR", false);
            break;
    }
    dirty_ = false;
}
