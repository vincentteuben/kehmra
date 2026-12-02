#include "crown_scene.h"

#include <cstdio>
#include <cstring>

#include "crown_animation.h"
#include "crown_bytecode.h"
#include "kehmra.h"

namespace crown_scene {
namespace {

uint8_t animated_bytecode[sizeof(crown_bytecode)];
const Output* target;

void clear(uint32_t color)
{
    target->canvas.fillRect(0, 0, canvas_width, canvas_height, color & 0x00ffffffu);
}

void span(uint16_t x, uint16_t y, uint16_t count, uint32_t color)
{
    scene_output::paint_span565(target->canvas_pixels + y * canvas_width + x, count, color);
}

} // namespace

bool start(const Output& output)
{
    target = &output;
    std::memcpy(animated_bytecode, crown_bytecode, sizeof(crown_bytecode));
    target->display.fillRect(0, 0, width, height, 0x00ffffffu);
    return true;
}

bool render(uint64_t time_us, const touch_t&)
{
    const float phase = std::fmod(time_us * (crown_animation::radians_per_second / 1e6),
                                  crown_animation::turn);
    for (const size_t offset : crown_point_offsets) {
        float point[2];
        std::memcpy(point, crown_bytecode + offset, sizeof(point));
        crown_animation::deform(point, phase);
        std::memcpy(animated_bytecode + offset, point, sizeof(point));
    }

    const video_t video{canvas_width, canvas_height, clear, nullptr, span, nullptr};
    const kehmra_status status = kehmra_execute(&video, animated_bytecode, sizeof(animated_bytecode));
    if (status.code != K_OK) {
        std::fprintf(stderr, "KEHMRA: %s (byte %zu)\n", kehmra_error(status.code), status.offset);
        return false;
    }
    target->present_canvas((width - canvas_width) / 2, 0);
    return true;
}

void stop()
{
    target = nullptr;
}

} // namespace crown_scene
