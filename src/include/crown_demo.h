#ifndef KEHMRA_CROWN_DEMO_H
#define KEHMRA_CROWN_DEMO_H

#include <stddef.h>
#include <stdint.h>
#include "touch.h"

namespace crown_demo {

constexpr int width = 1280;
constexpr int height = 720;
constexpr int canvas_side = 480;

// Both backends draw in native portrait coordinates for fast Tab5 transfers.
class Surface {
public:
    virtual ~Surface() = default;
    virtual void startWrite() {}
    virtual void endWrite() {}
    virtual void fillRect(int x, int y, int w, int h, uint32_t color) = 0;
    virtual void drawFastHLine(int x, int y, int w, uint32_t color) { fillRect(x, y, w, 1, color); }
    virtual void drawFastVLine(int x, int y, int h, uint32_t color) { fillRect(x, y, 1, h, color); }
    virtual void drawPixel(int x, int y, uint32_t color) { fillRect(x, y, 1, 1, color); }
    void drawCircle(int x, int y, int radius, uint32_t color);
    void fillCircle(int x, int y, int radius, uint32_t color);
};

struct Output {
    Surface& display;
    Surface& canvas;
    uint16_t* canvas_pixels; // Packed native-endian RGB565.
    void (*present_canvas)(int x, int y);
    void* (*allocate)(size_t bytes); // Memory released with free().
};

bool start(const Output& output);
void render(uint64_t time_us, const touch_t& touch);
void stop();
unsigned pulse_count();

} // namespace crown_demo
#endif
