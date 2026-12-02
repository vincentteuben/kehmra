#ifndef KEHMRA_SCENE_OUTPUT_H
#define KEHMRA_SCENE_OUTPUT_H

#include <stddef.h>
#include <stdint.h>
#include <algorithm>

namespace scene_output {

inline unsigned blend_channel(unsigned destination, unsigned source, unsigned mask)
{
    return (destination * (255 - mask) + source * mask + 127) / 255;
}

inline uint32_t blend_rgb(uint32_t destination, uint32_t source, uint32_t coverage)
{
    return blend_channel(destination >> 16 & 255, source >> 16 & 255, coverage >> 16) << 16 |
           blend_channel(destination >> 8 & 255, source >> 8 & 255, coverage >> 8 & 255) << 8 |
           blend_channel(destination & 255, source & 255, coverage & 255);
}

inline uint16_t rgb565(uint32_t rgb)
{
    return ((rgb & 0xf80000u) >> 8) | ((rgb & 0xfc00u) >> 5) | ((rgb & 0xf8u) >> 3);
}

inline uint32_t rgb888(uint16_t pixel)
{
    return ((pixel >> 11) * 255 / 31) << 16 |
           ((pixel >> 5 & 63) * 255 / 63) << 8 |
           (pixel & 31) * 255 / 31;
}

inline uint16_t blend565(uint16_t destination, uint32_t source, uint32_t coverage)
{
    const uint32_t rgb = blend_rgb(rgb888(destination), source, coverage);
    return ((rgb >> 16) * 31 + 127) / 255 << 11 |
           ((rgb >> 8 & 255) * 63 + 127) / 255 << 5 |
           ((rgb & 255) * 31 + 127) / 255;
}

inline void paint_span565(uint16_t* pixels, size_t count, uint32_t color)
{
    const unsigned alpha = color >> 24;
    if (alpha == 255) std::fill_n(pixels, count, rgb565(color));
    else for (size_t i = 0; i < count; ++i) pixels[i] = blend565(pixels[i], color, alpha * 0x010101u);
}

class Surface {
public:
    virtual ~Surface() = default;
    virtual void startWrite() {}
    virtual void endWrite() {}
    virtual void fillRect(int x, int y, int w, int h, uint32_t color) = 0;
    virtual uint32_t readPixel(int x, int y) = 0;
    virtual void drawFastHLine(int x, int y, int w, uint32_t color) { fillRect(x, y, w, 1, color); }
    virtual void drawFastVLine(int x, int y, int h, uint32_t color) { fillRect(x, y, 1, h, color); }
    virtual void drawPixel(int x, int y, uint32_t color) { fillRect(x, y, 1, 1, color); }

    void blendHLine(int x, int y, int w, uint32_t argb)
    {
        const unsigned alpha = argb >> 24;
        if (alpha == 255) drawFastHLine(x, y, w, argb & 0xffffffu);
        else for (int end = x + w; x < end; ++x) {
            drawPixel(x, y, blend_rgb(readPixel(x, y), argb, alpha * 0x010101u));
        }
    }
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
