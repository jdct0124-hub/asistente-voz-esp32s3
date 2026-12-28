#include <Arduino.h>
#include <WiFi.h>
#include <esp_heap_caps.h>
#include <stdio.h>

#include "../../config.h"
#include "../../devices.h"
#include "../../net.h"
#include "../../settings.h"
#include "../../voice.h"
#include "../app/Avisos.h"
#include "../chat/Conversation.h"
#include "../display/Theme.h"
#include "../llm/LlmTask.h"
#include "Draw.h"
#include "Screens.h"

/*
 * ESTADO: lo mismo que el "Panel" de la web, en una lista desplazable.
 *   Asistente (estado, palabra, nivel del micro) · WiFi · wit.ai ·
 *   Dispositivos · Ultima orden (oido -> LLM -> resultado) · Sistema · Avisos
 * Se refresca cada 500 ms (el nivel del micro, a 5 Hz).
 */

namespace {

constexpr int16_t W = SCREEN_W, H = SCREEN_H;
constexpr int16_t kTop = HEADER_H, kBottom = H - TAB_H;
constexpr int16_t kRowH = 15, kTitleH = 20;

const char* estadoVoz() {
    switch (Voice::state()) {
        case VS_IDLE: return "esperando la palabra";
        case VS_LISTENING: return "escuchando la orden";
        case VS_RECORDING: return "grabando";
        case VS_THINKING: return "transcribiendo (wit.ai)";
        case VS_EXECUTING: return "interpretando";
        case VS_OK: return "orden ejecutada";
        case VS_ERROR: return "no se entendi\xC3\xB3";
        default: return "apagado (sin WiFi o token)";
    }
}

}  // namespace

/* Una pasada "medir" (f == nullptr) y otra "dibujar": asi el alto total
 * sale de la misma logica que pinta. */
int32_t StatusScreen::layout(Frame* f, uint32_t now) {
    int32_t y = kTop + 4 - scroll_;
    char v[96];
    auto visible = [&](int16_t h) { return f && y + h > kTop && y < kBottom; };
    auto titulo = [&](const char* t) {
        if (visible(kTitleH)) draw::text(*f, 12, (int16_t)(y + 8), t, theme::SECTION);
        y += kTitleH;
    };
    auto fila = [&](const char* k, const char* val, uint16_t c) {
        if (visible(kRowH)) {
            draw::text(*f, 12, (int16_t)(y + 3), k, theme::META, 1, 100);
            draw::text(*f, 112, (int16_t)(y + 3), val, c, 1, W - 120);
        }
        y += kRowH;
    };
    auto texto = [&](const char* t, uint16_t c) {   /* puede ocupar varias lineas */
        const int cols = (W - 24) / 6;
        const int n = (int)strlen(t);
        for (int i = 0; i < n || i == 0; i += cols) {
            if (visible(kRowH)) {
                char line[64];
                strlcpy(line, t + i, (size_t)(cols + 1 < (int)sizeof line ? cols + 1 : sizeof line));
                draw::text(*f, 12, (int16_t)(y + 3), line, c);
            }
            y += kRowH;
        }
    };

    titulo("ASISTENTE");
    const bool vivo = Voice::state() == VS_LISTENING || Voice::state() == VS_RECORDING;
    fila("Estado", estadoVoz(), vivo ? theme::DANGER : theme::TEXT);
    snprintf(v, sizeof v, "%s (%s)", cfg.wakeMode == "offline" ? Voice::offlineWakeWord() : cfg.wakeWord.c_str(),
             cfg.wakeMode.c_str());
    fila("Palabra", v, theme::TEXT);
    {   /* vumetro del microfono */
        if (visible(kRowH)) {
            draw::text(*f, 12, (int16_t)(y + 3), "Micr\xC3\xB3" "fono", theme::META);
            const uint32_t nivel = Voice::nivel(), umbral = Voice::umbral() ? Voice::umbral() : 1;
            const int16_t bw = W - 124;
            int16_t lw = (int16_t)(bw * (nivel > umbral * 2 ? 1.0f : nivel / (2.0f * umbral)));
            f->fillRoundRect(112, (int16_t)(y + 3), bw, 8, 4, theme::DIVIDER);
            f->fillRoundRect(112, (int16_t)(y + 3), lw < 6 ? 6 : lw, 8, 4, nivel > umbral ? theme::SEND : theme::SWITCH_OFF);
            f->drawFastVLine(112 + bw / 2, (int16_t)(y + 1), 12, theme::DANGER);   /* el umbral */
        }
        y += kRowH;
    }

    titulo("WIFI");
    if (Net::mode() == NET_PORTAL) {
        snprintf(v, sizeof v, "portal: con\xC3\xA9" "ctate a \"%s\"", AP_SSID);
        fila("Modo", v, theme::DANGER);
    } else {
        fila("Red", Net::connected() ? WiFi.SSID().c_str() : cfg.ssid.c_str(), theme::TEXT);
        snprintf(v, sizeof v, "%s \xC2\xB7 %d%%", Net::connected() ? "conectado" : "sin conexi\xC3\xB3n", Net::signalPct());
        fila("Se\xC3\xB1" "al", v, Net::connected() ? theme::SEND : theme::DANGER);
        snprintf(v, sizeof v, "%s  (%s.local)", Net::ip().c_str(), HOSTNAME);
        fila("Web", v, theme::TEXT);
    }
    fila("wit.ai", cfg.witToken.length() ? "token configurado" : "falta el token (web > Ajustes)",
         cfg.witToken.length() ? theme::SEND : theme::DANGER);

    titulo("DISPOSITIVOS");
    int on = 0;
    for (uint8_t i = 0; i < Devices::count(); i++) on += Devices::get(i)->on;
    snprintf(v, sizeof v, "%d / %u  \xC2\xB7  PWM %d/%d", on, Devices::count(), Devices::pwmChannelsUsed(), LEDC_MAX_CHANNELS);
    fila("Activos", v, theme::TEXT);
    fila("MQTT", Net::mqttConnected() ? "conectado" : "no", theme::TEXT);

    titulo("\xC3\x9ALTIMA ORDEN");
    const conversation::Last& l = conversation::last();
    if (!l.at) {
        texto("Todav\xC3\xAD" "a ninguna", theme::META);
    } else {
        snprintf(v, sizeof v, "\"%s\"", l.heard);
        texto(v, theme::TEXT);
        if (l.llm[0]) {
            snprintf(v, sizeof v, "LLM: %s (%d%%)", l.llm, (int)(l.confidence * 100 + 0.5f));
            texto(v, theme::VALUE);
        }
        snprintf(v, sizeof v, "%s %s [%s, %lu ms]", l.ok ? "\xE2\x9C\x93" : "\xE2\x9C\x97", l.result,
                 l.via == chat::Via::LLM ? "LLM" : l.via == chat::Via::RULES ? "reglas" : "charla", (unsigned long)l.ms);
        texto(v, l.ok ? theme::SEND : theme::DANGER);
    }

    titulo("SISTEMA");
    const uint32_t s = now / 1000;
    snprintf(v, sizeof v, "%luh %02lum  \xC2\xB7  v%s", (unsigned long)(s / 3600), (unsigned long)(s / 60 % 60), FW_VERSION);
    fila("Encendido", v, theme::TEXT);
    snprintf(v, sizeof v, "%u KB  \xC2\xB7  PSRAM %u KB", (unsigned)(heap_caps_get_free_size(MALLOC_CAP_INTERNAL) / 1024),
             (unsigned)(heap_caps_get_free_size(MALLOC_CAP_SPIRAM) / 1024));
    fila("RAM libre", v, theme::TEXT);
    const llmTask::Info& li = llmTask::info();
    if (li.ok) snprintf(v, sizeof v, "%.1f M par\xC3\xA1metros \xC2\xB7 %.1f tok/s", li.params / 1e6f, llmTask::lastTokPerSec());
    else snprintf(v, sizeof v, "no cargado: %s", li.error);
    fila("Modelo", v, li.ok ? theme::TEXT : theme::DANGER);

    if (avisos::count()) {
        titulo("AVISOS");
        for (int i = 0; i < avisos::count(); i++) texto(avisos::get(i), theme::DANGER);
    }
    return y + scroll_ - kTop + 8;
}

void StatusScreen::enter(uint32_t) { dirty_ = true; }

bool StatusScreen::needsRender(uint32_t now) {
    const uint32_t periodo = (Voice::state() == VS_IDLE || Voice::state() == VS_LISTENING) ? 200 : 500;
    if (now - lastAt_ >= periodo) {
        lastAt_ = now;
        dirty_ = true;
    }
    return dirty_;
}

bool StatusScreen::canDrag(int16_t, int16_t y) const { return y >= kTop && y < kBottom; }

void StatusScreen::onDrag(int16_t dy) {
    scroll_ -= dy;
    if (scroll_ > maxScroll_) scroll_ = maxScroll_;
    if (scroll_ < 0) scroll_ = 0;
    dirty_ = true;
}

void StatusScreen::render(Frame& f, uint32_t now) {
    f.fillRect(0, kTop, W, kBottom - kTop, theme::PAGE);
    const int32_t total = layout(&f, now);
    maxScroll_ = total > kBottom - kTop ? total - (kBottom - kTop) : 0;
    f.fillRect(0, 0, W, HEADER_H, theme::HEADER);
    draw::text(f, 12, 3, "Estado", theme::HEADER_TEXT, 2);
    draw::text(f, 12, 22, "lo mismo que el Panel de la web", theme::HEADER_SUB);
    dirty_ = false;
}
