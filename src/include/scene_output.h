#ifndef KEHMRA_SCENE_OUTPUT_H
#define KEHMRA_SCENE_OUTPUT_H

#include <stddef.h>
#include <stdint.h>

namespace scene_output {

class Surface {
public:
    virtual ~Surface() = default;
    virtual void startWrite() {}
    virtual void endWrite() {}
    virtual void fillRect(int x, int y, int w, int h, uint32_t color) = 0;
    virtual void drawFastHLine(int x, int y, int w, uint32_t color) { fillRect(x, y, w, 1, color); }
    virtual void drawFastVLine(int x, int y, int h, uint32_t color) { fillRect(x, y, 1, h, color); }
    virtual void drawPixel(int x, int y, uint32_t color) { fillRect(x, y, 1, 1, color); }
};

struct Output {
    Surface& display;
    Surface& canvas;
    uint16_t* canvas_pixels; // Packed native-endian RGB565.
    void (*present_canvas)(int x, int y);
    void* (*allocate)(size_t bytes); // Memory released with free().
};

} // namespace scene_output
#endif
