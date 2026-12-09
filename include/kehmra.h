#pragma once
#include <stddef.h>
#include <stdint.h>
#include "display.h"

enum class KehmraStatus { ok, invalid_argument, invalid_path, out_of_memory, limit, invalid_svg, unsupported };
enum class FillRule { nonzero, evenodd };

// Straight alpha, 0xRRGGBBAA, as in RASTA's RGBA8888 Display.
struct KehmraPaint {
    uint32_t fill = 0x000000FFu;
    uint32_t stroke = 0;
    float stroke_width = 1;
    FillRule rule = FillRule::nonzero;
};

struct KehmraContext;
class Kehmra {
public:
    explicit Kehmra(Display& display);
    ~Kehmra();
    Kehmra(const Kehmra&) = delete;
    Kehmra& operator=(const Kehmra&) = delete;
    KehmraStatus status() const;
    void begin_path();
    void move_to(float x, float y);
    void line_to(float x, float y);
    void quadratic_to(float cx, float cy, float x, float y);
    void cubic_to(float cx1, float cy1, float cx2, float cy2, float x, float y);
    void close_path();
    void draw_path(const KehmraPaint& paint);
    void line(float x1, float y1, float x2, float y2, const KehmraPaint& paint);
    void rect(float x, float y, float w, float h, const KehmraPaint& paint);
    void ellipse(float x, float y, float rx, float ry, const KehmraPaint& paint);
    void circle(float x, float y, float r, const KehmraPaint& paint);
    // xMidYMid meet. Coordinates map to the entire display.
    void view_box(float x, float y, float w, float h);
    void reset_view_box();
    // ASCII vector text: x is left edge, y is baseline, size is nominal em height.
    // Fixed 32-unit advance, scaled by size; unsupported bytes use '?'.
    static float text_width(const char* value,float size);
    KehmraStatus text(float x,float y,const char* value,float size,uint32_t color=0x000000FFu);
    // Paints onto the existing display. Does not clear it.
    // Unsupported SVG returns an error; prior shapes may have been drawn.
    KehmraStatus render_svg(const char* xml, size_t size);
private:
    Display& display_;
    KehmraContext* context_;
};
