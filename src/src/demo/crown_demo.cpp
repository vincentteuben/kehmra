#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "crown_demo.h"
#include "kehmra.h"
#include "crown_bytecode.h"

namespace crown_demo {
namespace {

void draw_circle(Surface& target, int x, int y, int radius, uint32_t color);
void fill_circle(Surface& target, int x, int y, int radius, uint32_t color);

constexpr int pose_count = 64;
constexpr int star_count = 150;
constexpr float turn = 6.283185307f;
constexpr uint64_t pulse_lifetime_us = 720000;
constexpr int panel_width = height;
constexpr int panel_height = width;
constexpr int origin_x = (panel_width - canvas_side) / 2;
constexpr int origin_y = (panel_height - canvas_side) / 2;

struct Span {
    uint16_t x, y, width;
    uint8_t paint, alpha;
};

struct Star {
    int x, y;
    uint32_t color;
};

struct Pulse {
    int x, y;
    uint64_t start_us;
    bool active;
};

const Output* output;
uint16_t* backdrop;
Span* poses[pose_count];
size_t span_counts[pose_count];
std::vector<Span> recorded_spans;
Star stars[star_count];
Pulse pulses[4];
Pulse previous_pulses[4];
uint64_t previous_time_us;
unsigned received_pulses;

uint16_t rgb565(uint32_t rgb)
{
    return ((rgb & 0xf80000u) >> 8) | ((rgb & 0xfc00u) >> 5) | ((rgb & 0xf8u) >> 3);
}

uint32_t background(int x, int y)
{
    // Work in the panel's native orientation. Quantized coordinates match
    // the background tiles drawn directly onto the surrounding display.
    const int dx = std::abs((x & ~7) - panel_width / 2);
    const int dy = std::abs((y & ~7) - panel_height / 2);
    const int light = std::max(0, 27 - dx / 14 - dy / 24);
    const int violet = std::max(0, 24 - std::abs((y & ~7) - 320) / 18 - dx / 22);
    const int cyan = std::max(0, 24 - std::abs((y & ~7) - 960) / 18 - dx / 22);
    return ((5 + light / 3 + violet) << 16)
         | ((8 + light / 2 + cyan) << 8)
         | (22 + light + violet + cyan);
}

uint32_t spectrum(unsigned index)
{
    constexpr uint32_t stops[] = {
        0x43f5ff, 0x5880ff, 0xa960ff, 0xff56b6, 0xff8a59, 0xffe484, 0x43f5ff
    };
    const unsigned section = (index >> 5) % 6;
    const unsigned amount = index & 31;
    uint32_t rgb = 0;
    for (unsigned shift : {0u, 8u, 16u}) {
        const unsigned a = (stops[section] >> shift) & 255;
        const unsigned b = (stops[section + 1] >> shift) & 255;
        rgb |= ((a * (32 - amount) + b * amount) >> 5) << shift;
    }
    return rgb;
}

void record_span(uint16_t x, uint16_t y, uint16_t width, uint32_t color)
{
    uint8_t paint = 1;
    switch (color & 0x00ffffff) {
    case 0x000000: paint = 0; break;
    case 0x996329: paint = 2; break;
    case 0x388522: paint = 3; break;
    default: break;
    }
    recorded_spans.push_back({x, y, width, paint, static_cast<uint8_t>(color >> 24)});
}

bool record_pose(float phase, uint64_t time_us, bool interactive)
{
    uint8_t bytecode[sizeof(crown_bytecode)];
    std::memcpy(bytecode, crown_bytecode, sizeof(bytecode));
    float box[4];
    std::memcpy(box, bytecode + crown_viewbox_offset, sizeof(box));
    const float native_box[] = {box[1], box[0], box[3], box[2]};
    std::memcpy(bytecode + crown_viewbox_offset, native_box, sizeof(native_box));
    const video_t video = {canvas_side, canvas_side, [](uint32_t) {},
                           nullptr, record_span, nullptr};
    recorded_spans.clear();
    bool changed = false;
    const float scale = canvas_side / std::max(native_box[2], native_box[3]);
    for (const size_t offset : crown_point_offsets) {
            float xy[2];
            std::memcpy(xy, crown_bytecode + offset, sizeof(xy));
            const float dx = 2.4f * std::sin(xy[1] * 0.057f - phase)
                           + 0.8f * std::sin(xy[0] * 0.07f + 2 * phase);
            const float dy = 1.8f * std::sin(xy[0] * 0.063f + phase)
                           + 0.7f * std::sin(xy[1] * 0.08f - 2 * phase);
            float rotated[] = {2 * box[1] + box[3] - xy[1] - dy, xy[0] + dx};
            if (interactive) {
                for (const auto& pulse : pulses) {
                    if (!pulse.active) continue;
                    const float t = float(time_us - pulse.start_us) / pulse_lifetime_us;
                    const float px = origin_x + (rotated[0] - native_box[0]) * scale
                                   + (canvas_side - native_box[2] * scale) * 0.5f - pulse.x;
                    const float py = origin_y + (rotated[1] - native_box[1]) * scale
                                   + (canvas_side - native_box[3] * scale) * 0.5f - pulse.y;
                    const float distance = std::sqrt(px * px + py * py);
                    const float radius = 12.0f + t * 225.0f;
                    const float band = std::max(0.0f, 1.0f - std::abs(distance - radius) / 52.0f);
                    const float impulse = std::max(0.0f, 1.0f - distance / 105.0f)
                                        * std::max(0.0f, 1.0f - t * 3.5f);
                    const float force = (band * band + impulse) * (1.0f - t);
                    if (force > 0.0f) {
                        const float amount = 23.0f * force / (scale * std::max(10.0f, distance));
                        rotated[0] += px * amount;
                        rotated[1] += py * amount;
                        changed = true;
                    }
                }
            }
            std::memcpy(bytecode + offset, rotated, sizeof(rotated));
    }
    return (!interactive || changed)
        && kehmra_execute(&video, bytecode, sizeof(bytecode)).code == K_OK;
}

void draw_backdrop()
{
    auto& display = output->display;
    display.startWrite();
    for (int y = 0; y < panel_height; y += 8) {
        for (int x = 0; x < panel_width; x += 8) {
            display.fillRect(x, y, 8, 8, background(x, y));
        }
    }
    uint32_t random_state = 0x1afed124u;
    for (auto& star : stars) {
        random_state = random_state * 1664525u + 1013904223u;
        star.x = (random_state >> 12) % panel_width;
        random_state = random_state * 1664525u + 1013904223u;
        star.y = (random_state >> 12) % panel_height;
        star.color = (random_state & 7) == 0 ? 0x91a7fb : 0x454674;
        display.drawPixel(star.x, star.y, star.color);
    }
    display.endWrite();

    for (int y = 0; y < canvas_side; ++y) {
        for (int x = 0; x < canvas_side; ++x) {
            const uint32_t rgb = background(origin_x + x, origin_y + y);
            backdrop[y * canvas_side + x] = rgb565(rgb);
        }
    }
    for (const auto& star : stars) {
        const int x = star.x - origin_x;
        const int y = star.y - origin_y;
        if (x >= 0 && x < canvas_side && y >= 0 && y < canvas_side) {
            backdrop[y * canvas_side + x] = rgb565(star.color);
        }
    }
}

void ribbons(unsigned step)
{
    auto& display = output->display;
    display.startWrite();
    for (int side : {-1, 1}) {
        const int center = panel_height / 2 + side * 395;
        for (int column = 0; column < 35; ++column) {
            const int y = center + (column - 17) * 7;
            const float phase = turn * step / 192.0f + column * 0.18f + side;
            const float envelope = std::sin(turn * (column + 1) / 72.0f);
            const int length = 11 + static_cast<int>(envelope * (48 + 28 * std::sin(phase)
                                 + 13 * std::sin(phase * 2 - 0.4f)));
            const int mid = panel_width / 2;
            display.drawFastHLine(mid - 104, y, 208, background(mid, y));
            const uint32_t rgb = spectrum(step + column * 3 + (side < 0 ? 48 : 0));
            display.drawFastHLine(mid - length, y, length * 2, rgb);
            display.drawPixel(mid - length - 2, y, 0xb9c5eb);
            display.drawPixel(mid + length + 1, y, 0xb9c5eb);
        }
    }
    display.endWrite();
}

void draw_scene(uint64_t time_us)
{
    auto& canvas = output->canvas;
    const unsigned color_step = (time_us / 15000) % 192;
    const unsigned pose = (time_us % 2300000) * pose_count / 2300000;
    const float orbit = turn * (time_us % 4600000) / 4600000.0f;
    const bool active = std::any_of(pulses, pulses + 4,
                                    [](const Pulse& pulse) { return pulse.active; });
    const bool interactive = active && record_pose(turn * pose / pose_count, time_us, true);
    const Span* spans = interactive ? recorded_spans.data() : poses[pose];
    const size_t span_count = interactive ? recorded_spans.size() : span_counts[pose];
    std::memcpy(output->canvas_pixels, backdrop, canvas_side * canvas_side * sizeof(uint16_t));

    constexpr int center = canvas_side / 2;
    canvas.startWrite();
    draw_circle(canvas, center, center, 195, 0x353065u);
    draw_circle(canvas, center, center, 210, 0x26254cu);
    for (int orbit_index = 0; orbit_index < 3; ++orbit_index) {
        for (int trail = 26; trail >= 0; --trail) {
            const float angle = orbit * (orbit_index == 1 ? -1 : 1)
                              + orbit_index * turn / 3.0f - trail * 0.026f;
            const int x = center + static_cast<int>((194 + orbit_index * 7) * std::cos(angle));
            const int y = center + static_cast<int>((194 + orbit_index * 7) * std::sin(angle));
            const uint32_t color = spectrum(color_step + orbit_index * 58 + trail);
            fill_circle(canvas, x, y, trail == 0 ? 5 : 1 + (26 - trail) / 9, color);
            if (trail == 0) {
                canvas.drawFastHLine(x - 9, y, 19, 0xe9f8ffu);
                canvas.drawFastVLine(x, y - 9, 19, 0xe9f8ffu);
            }
        }
    }

    for (size_t index = 0; index < span_count; ++index) {
        const auto& span = spans[index];
        const int x = span.x + 5, y = span.y + 5;
        if (x < canvas_side && y < canvas_side) {
            scene_output::paint_span565(output->canvas_pixels + y * canvas_side + x,
                                        std::min(int(span.width), canvas_side - x),
                                        uint32_t(span.alpha) << 24 | 0x462e7fu);
        }
    }
    // Each scanline reuses one hue. Distinct gemstone colors cycle separately.
    uint32_t gradient[canvas_side];
    for (int y = 0; y < canvas_side; ++y) {
        gradient[y] = spectrum(color_step + y / 3);
    }
    const uint32_t gems[] = {0, spectrum(color_step + 78), spectrum(color_step + 128),
                             spectrum(color_step + 170)};
    for (size_t index = 0; index < span_count; ++index) {
        const auto& span = spans[index];
        const uint32_t color = span.paint ? gems[span.paint] : gradient[span.y];
        scene_output::paint_span565(output->canvas_pixels + span.y * canvas_side + span.x,
                                    span.width, uint32_t(span.alpha) << 24 | color);
    }
    canvas.endWrite();
    output->present_canvas(origin_x, origin_y);
    ribbons((time_us / 14000) % 192);
}

template <typename Plot>
void outline_circle(int cx, int cy, int radius, Plot plot)
{
    int x = radius;
    int y = 0;
    int error = 1 - radius;
    while (x >= y) {
        plot(cx + x, cy + y);
        plot(cx - x, cy + y);
        plot(cx + x, cy - y);
        plot(cx - x, cy - y);
        plot(cx + y, cy + x);
        plot(cx - y, cy + x);
        plot(cx + y, cy - x);
        plot(cx - y, cy - x);
        ++y;
        if (error < 0) {
            error += 2 * y + 1;
        } else {
            --x;
            error += 2 * (y - x) + 1;
        }
    }
}

void draw_pulses(const Pulse (&list)[4], uint64_t time_us, bool erase)
{
    auto& display = output->display;
    display.startWrite();
    for (const auto& pulse : list) {
        if (!pulse.active) continue;
        const float age = float(time_us - pulse.start_us) / pulse_lifetime_us;
        const int radius = 12 + static_cast<int>(age * 225.0f);
        const uint32_t color = spectrum(48 + static_cast<unsigned>(age * 96));
        for (int band : {-6, 0, 1, 7}) {
            const float strength = (1.0f - age) * (band == 0 || band == 1 ? 1.0f : 0.3f);
            outline_circle(pulse.x, pulse.y, radius + band, [&](int x, int y) {
                if (x < 0 || x >= panel_width || y < 0 || y >= panel_height) return;
                const uint32_t base = background(x, y);
                uint32_t rgb = base;
                if (!erase) {
                    rgb = 0;
                    for (int shift : {0, 8, 16}) {
                        const int a = (base >> shift) & 255;
                        const int b = (color >> shift) & 255;
                        rgb |= static_cast<uint32_t>(a + (b - a) * strength) << shift;
                    }
                }
                display.drawPixel(x, y, rgb);
            });
        }
    }
    if (erase) {
        for (const auto& star : stars) {
            display.drawPixel(star.x, star.y, star.color);
        }
    }
    display.endWrite();
}

void draw_circle(Surface& target, int x, int y, int radius, uint32_t color)
{
    outline_circle(x, y, radius, [&](int px, int py) { target.drawPixel(px, py, color); });
}

void fill_circle(Surface& target, int x, int y, int radius, uint32_t color)
{
    for (int dy = -radius; dy <= radius; ++dy) {
        const int dx = static_cast<int>(std::sqrt(float(radius * radius - dy * dy)));
        target.drawFastHLine(x - dx, y + dy, 2 * dx + 1, color);
    }
}

} // namespace

bool start(const Output& target)
{
    output = &target;
    backdrop = static_cast<uint16_t*>(output->allocate(canvas_side * canvas_side * sizeof(uint16_t)));
    if (!backdrop) {
        stop();
        return false;
    }
    for (int pose = 0; pose < pose_count; ++pose) {
        if (!record_pose(turn * pose / pose_count, 0, false)) {
            stop();
            return false;
        }
        span_counts[pose] = recorded_spans.size();
        if (recorded_spans.empty()) continue;
        poses[pose] = static_cast<Span*>(output->allocate(span_counts[pose] * sizeof(Span)));
        if (!poses[pose]) {
            stop();
            return false;
        }
        std::copy(recorded_spans.begin(), recorded_spans.end(), poses[pose]);
    }
    draw_backdrop();
    return true;
}

void stop()
{
    std::free(backdrop);
    backdrop = nullptr;
    for (auto& pose : poses) {
        std::free(pose);
        pose = nullptr;
    }
    std::vector<Span>().swap(recorded_spans);
    output = nullptr;
    for (auto& pulse : pulses) pulse = {};
    for (auto& pulse : previous_pulses) pulse = {};
    received_pulses = 0;
    previous_time_us = 0;
}

void render(uint64_t time_us, const touch_t& touch)
{
    if (std::any_of(previous_pulses, previous_pulses + 4,
                    [](const Pulse& pulse) { return pulse.active; })) {
        draw_pulses(previous_pulses, previous_time_us, true);
    }
    for (auto& pulse : pulses) {
        pulse.active = pulse.active && time_us - pulse.start_us < pulse_lifetime_us;
    }
    touch_event_t event;
    while (touch.read_event(touch.context, &event)) {
        if (event.type != TOUCH_DOWN || event.x >= touch.width || event.y >= touch.height) continue;
        auto* next = std::find_if(pulses, pulses + 4, [](const Pulse& pulse) { return !pulse.active; });
        if (next == pulses + 4) {
            next = std::min_element(pulses, pulses + 4,
                                    [](const Pulse& a, const Pulse& b) { return a.start_us < b.start_us; });
        }
        *next = {height - 1 - event.y, event.x, time_us, true};
        ++received_pulses;
    }
    draw_scene(time_us);
    if (std::any_of(pulses, pulses + 4, [](const Pulse& pulse) { return pulse.active; })) {
        draw_pulses(pulses, time_us, false);
    }
    std::copy(pulses, pulses + 4, previous_pulses);
    previous_time_us = time_us;
}

unsigned pulse_count()
{
    return received_pulses;
}

} // namespace crown_demo
