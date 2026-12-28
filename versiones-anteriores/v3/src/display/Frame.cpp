#include "Frame.h"

#include <esp_heap_caps.h>
#include <string.h>

#include "../config/PantallaConfig.h"
#include "Display.h"

namespace {
constexpr int16_t kBand = 8;
}

bool Frame::allocate() {
    if (ready()) return true;
    const size_t bytes = (size_t)width() * height() * sizeof(uint16_t);
    buffer = static_cast<uint16_t*>(heap_caps_calloc(1, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    prev_ = static_cast<uint16_t*>(heap_caps_calloc(1, bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    full_ = true;
    return ready();
}

void Frame::present() {
    if (!ready()) return;
    const int16_t W = width(), H = height();
    const size_t rowBytes = (size_t)W * sizeof(uint16_t);
    lastPixels_ = 0;
    for (int16_t y0 = 0; y0 < H; y0 += kBand) {
        const int16_t rows = (y0 + kBand <= H) ? kBand : (int16_t)(H - y0);
        int16_t minX = W, maxX = -1;
        for (int16_t y = y0; y < y0 + rows; y++) {
            const uint16_t* a = buffer + (size_t)y * W;
            const uint16_t* b = prev_ + (size_t)y * W;
            if (full_) { minX = 0; maxX = W - 1; break; }
            if (memcmp(a, b, rowBytes) == 0) continue;
            int16_t l = 0, r = W - 1;
            while (l < minX && a[l] == b[l]) l++;
            while (r > maxX && a[r] == b[r]) r--;
            if (l < minX) minX = l;
            if (r > maxX) maxX = r;
        }
        if (maxX < minX) continue;
        const int16_t w = (int16_t)(maxX - minX + 1);
        display::pushRect(buffer, W, minX, y0, w, rows);
        for (int16_t y = y0; y < y0 + rows; y++)
            memcpy(prev_ + (size_t)y * W + minX, buffer + (size_t)y * W + minX, (size_t)w * sizeof(uint16_t));
        lastPixels_ += (uint32_t)w * rows;
    }
    full_ = false;
}

Frame& frame() {
    static Frame f(SCREEN_W, SCREEN_H);
    return f;
}
