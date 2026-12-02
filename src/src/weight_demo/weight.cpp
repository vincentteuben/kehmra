#include "weight_demo.h"
#include "kehmra.h"

#include <cmath>
#include <cstdio>

namespace weight_demo {
namespace {

constexpr uint32_t background = 0x0c1022, card = 0x252525;
constexpr uint32_t accent = 0x319bea, white = 0xffffff;
constexpr int center = width / 2;
constexpr int button_y = 760, radius = 98;
constexpr int button_x[] = {center - 124, center + 124};
constexpr int minimum = 0, maximum = 999;

Surface* screen;
int value;
int pressed;
uint8_t pointer;
bool inside;

// Draw a rounded box with full-width middle rows and circular corners.
void rounded(int x, int y, int w, int h, int r, uint32_t color)
{
    screen->fillRect(x, y + r, w, h - 2 * r, color);
    for (int row = 0; row < r; ++row) {
        const float dy = r - row - 0.5f;
        const int inset = r - static_cast<int>(std::sqrt(r * r - dy * dy) + 0.5f);
        screen->drawFastHLine(x + inset, y + row, w - 2 * inset, color);
        screen->drawFastHLine(x + inset, y + h - 1 - row, w - 2 * inset, color);
    }
}

void text_span(uint16_t x, uint16_t y, uint16_t count, uint32_t color)
{
    screen->blendHLine(x, y, count, color);
}

void label(const char* text, int baseline, int size, uint32_t color)
{
    const video_t video{width, height, nullptr, nullptr, text_span, nullptr};
    float advance = 0;
    for (const char* c = text; *c; ++c) {
        advance += kehmra_glyph_advance(*c, c[1], size);
    }
    kehmra_draw_string(&video, center - advance / 2, baseline, size, 0xff000000u | color, text);
}

void draw_value()
{
    char text[sizeof("999")];
    std::snprintf(text, sizeof(text), "%d", value);
    screen->fillRect(146, 494, 428, 157, card);
    label(text, 630, 154, white);
}

void draw_button(int index, bool down)
{
    const int x = button_x[index];
    rounded(x - radius, button_y - radius + 12, 2 * radius, 2 * radius, radius, 0x1d1d1e);
    rounded(x - radius, button_y - radius, 2 * radius, 2 * radius, radius,
            down ? 0x185f98 : 0x494c5b);
    rounded(x - 37, button_y - 8, 74, 16, 8, white);
    if (index == 1) rounded(x - 8, button_y - 37, 16, 74, 8, white);
}

int hit(const touch_event_t& event)
{
    const int dy = int(event.y) - button_y;
    if (dy < -radius || dy > radius) return -1;
    for (int index = 0; index < 2; ++index) {
        const int dx = int(event.x) - button_x[index];
        if (dx >= -radius && dx <= radius && dx * dx + dy * dy <= radius * radius) return index;
    }
    return -1;
}

} // namespace

bool start(const Output& output)
{
    screen = &output.display;
    value = 61;
    pressed = -1;
    inside = false;
    screen->startWrite();
    screen->fillRect(0, 0, width, height, background);
    rounded(67, 300, 586, 680, 36, card);
    label("WEIGHT", 476, 54, accent);
    draw_value();
    draw_button(0, false);
    draw_button(1, false);
    screen->endWrite();
    return true;
}

void render(uint64_t, const touch_t& touch)
{
    touch_event_t event;
    while (touch.read_event(touch.context, &event)) {
        const int button = hit(event);
        if (pressed < 0) {
            if (event.type != TOUCH_DOWN || button < 0) continue;
            pressed = button;
            pointer = event.id;
            inside = true;
            screen->startWrite();
            draw_button(pressed, true);
            screen->endWrite();
        } else if (event.id == pointer) {
            const bool over = button == pressed;
            if (event.type == TOUCH_MOVE && over != inside) {
                inside = over;
                screen->startWrite();
                draw_button(pressed, inside);
                screen->endWrite();
            } else if (event.type == TOUCH_UP || event.type == TOUCH_CANCEL) {
                screen->startWrite();
                draw_button(pressed, false);
                const int next = value + (pressed == 0 ? -1 : 1);
                if (event.type == TOUCH_UP && over && next >= minimum && next <= maximum) {
                    value = next;
                    draw_value();
                }
                screen->endWrite();
                pressed = -1;
            }
        }
    }
}

void stop() { screen = nullptr; }

} // namespace weight_demo
