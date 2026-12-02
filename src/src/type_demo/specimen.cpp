#include "type_demo.h"
#include "kehmra.h"

#include <algorithm>
#include <cstdlib>
#include <vector>

namespace type_demo {
namespace {

struct Span { uint16_t x, y, width; uint8_t alpha; };
std::vector<Span> sample;
const Output* output;
uint64_t last_frame;
kehmra_result drawing_error;
int band_offset;
bool gradient;
constexpr int sample_x = 42, sample_y = 358;
constexpr uint32_t colors[] = {0x67e8de, 0x7ca1ff, 0xc98bfe, 0xff80a8, 0xffb16c, 0xe9f395};
constexpr int color_count = sizeof(colors) / sizeof(colors[0]);

uint32_t spectrum(int step)
{
    const unsigned index = (step / 48) % color_count;
    const unsigned weight = step % 48;
    const uint32_t a = colors[index], b = colors[(index + 1) % color_count];
    uint32_t rgb = 0;
    for (unsigned shift : {0u, 8u, 16u}) {
        rgb |= (((a >> shift & 255) * (48 - weight) +
                 (b >> shift & 255) * weight) / 48) << shift;
    }
    return rgb;
}

void display_span(uint16_t x, uint16_t y, uint16_t count, uint32_t color)
{
    if (gradient) color = (color & 0xff000000u) | spectrum(band_offset + y);
    output->display.blendHLine(x, y, count, color);
}

void sample_span(uint16_t x, uint16_t y, uint16_t count, uint32_t color)
{
    sample.push_back({x, y, count, static_cast<uint8_t>(color >> 24)});
}

const video_t display_video{width, height, nullptr, nullptr, display_span, nullptr};
const video_t sample_video{canvas_side, canvas_side, nullptr, nullptr, sample_span, nullptr};

void text(int x, int baseline, int size, uint32_t color, const char* value)
{
    const auto status = kehmra_draw_string(&display_video, x, baseline, size, 0xff000000u | color, value);
    if (status.code != K_OK) drawing_error = status.code;
}

void specimen()
{
    auto& screen = output->display;
    screen.startWrite();
    for (int y = 0; y < height; y += 8) {
        const int brightness = 9 - std::min(9, std::abs(y - 225) / 85);
        screen.fillRect(0, y, width, 8, 0x0b1021 + (brightness << 8) + 2 * brightness);
    }
    screen.fillRect(43, 52, 4, 23, colors[0]);
    text(55, 71, 29, 0xa9b8d5, "KEHMRA / TYPE SPECIMEN");

    text(45, 193, 153, 0x292f56, "Type in");
    text(45, 315, 153, 0x292f56, "color.");
    gradient = true;
    band_offset = 142;
    text(40, 188, 153, 0xffffff, "Type in");
    band_offset = 191;
    text(40, 310, 153, 0xffffff, "color.");
    gradient = false;
    for (int bar = 0; bar < color_count; ++bar) {
        const int y = 212 + bar * 17;
        const int x = 515 + bar * 15;
        screen.fillRect(x, y, 676 - x, 3, colors[bar]);
        screen.fillRect(x - 9, y - 2, 4, 7, colors[bar]);
    }

    screen.fillRect(340, sample_y, 338, canvas_side, 0x18223d);
    screen.fillRect(340, sample_y, 338, 3, colors[1]);
    text(360, 410, 53, 0xf3f4ff, "Roboto");
    text(360, 448, 37, 0xc7d6ef, "Regular");
    screen.drawFastHLine(360, 470, 294, 0x35435d);
    text(360, 519, 34, colors[0], "96 ASCII slots");
    text(360, 562, 31, 0xa9b8d5, "Vector outlines");
    text(360, 605, 26, 0xa9b8d5, "Aa  Bb  Cc  123");

    text(42, 688, 32, 0xe2ebff, "ASCII 20 - 7F");
    for (int row = 0; row < 6; ++row) {
        for (int col = 0; col < 16; ++col) {
            const int x = 42 + col * 40, y = 708 + row * 52;
            screen.fillRect(x, y, 36, 47, 0x17223c);
            screen.drawFastHLine(x, y, 36, colors[row]);
            const char glyph[] = {static_cast<char>(0x20 + row * 16 + col), '\0'};
            text(x + 6, y + 34, 30, colors[row], glyph);
        }
    }
    screen.drawFastHLine(42, 1050, 636, 0x38435d);
    text(42, 1096, 43, 0xf1edff, "Sphinx of black quartz,");
    text(42, 1146, 43, colors[4], "judge my vow.");
    for (int i = 0; i < color_count; ++i) {
        screen.fillRect(42 + i * 106, 1196, 103, 5, colors[i]);
    }
    screen.endWrite();
}

void animate_sample(int step)
{
    auto& canvas = output->canvas;
    canvas.startWrite();
    canvas.fillRect(0, 0, canvas_side, canvas_side, 0x141d36);
    canvas.fillRect(0, 0, canvas_side, 3, colors[3]);
    canvas.drawFastHLine(18, 220, canvas_side - 36, 0x455475);
    canvas.drawFastHLine(18, 82, canvas_side - 36, 0x2a3656);
    for (int x : {18, 257}) {
        for (int y : {82, 220}) canvas.fillRect(x, y - 3, 5, 7, 0x60749b);
    }
    for (const auto& span : sample) {
        const int x = span.x + 3, y = span.y + 4;
        if (x < canvas_side && y < canvas_side) {
            scene_output::paint_span565(output->canvas_pixels + y * canvas_side + x,
                                        std::min(int(span.width), canvas_side - x),
                                        uint32_t(span.alpha) << 24 | 0x33294d);
        }
    }
    for (const auto& span : sample) {
        scene_output::paint_span565(output->canvas_pixels + span.y * canvas_side + span.x,
                                    span.width, uint32_t(span.alpha) << 24 | spectrum(span.y + step));
    }
    canvas.endWrite();
    output->present_canvas(sample_x, sample_y);
}

} // namespace

bool start(const Output& target)
{
    if (!target.canvas_pixels) return false;
    output = &target;
    last_frame = 0;
    drawing_error = K_OK;
    sample.clear();
    sample.reserve(600);
    if (kehmra_draw_string(&sample_video, 14, 220, 199, 0xffffffffu, "Aa").code != K_OK) {
        return false;
    }
    specimen();
    if (drawing_error != K_OK) return false;
    animate_sample(0);
    return true;
}

void render(uint64_t time_us, const touch_t& touch)
{
    touch_event_t ignored;
    while (touch.read_event(touch.context, &ignored)) {}
    const uint64_t frame = time_us / 50000;
    if (frame == last_frame) return;
    last_frame = frame;
    animate_sample(static_cast<int>((frame % (48 * color_count)) * 3));
}

void stop()
{
    sample.clear();
    output = nullptr;
}

} // namespace type_demo
