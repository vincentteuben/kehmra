#include <M5Unified.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

#include "kehmra.h"
#include "crown_bytecode.h"
#include "scene_output.h"

namespace {

M5Canvas frame(&M5.Display);
video_t video{};
uint8_t animated_bytecode[sizeof(crown_bytecode)];
int frame_x;
int frame_y;
int crop_x;
int crop_y;
uint32_t last_frame_us;
uint32_t fps_window_ms;
unsigned frames_rendered;
uint32_t raster_time_us;
uint32_t present_time_us;
float phase;
float viewbox[4];
bool clockwise;

void rotate_point(float x, float y, float (&rotated)[2])
{
    rotated[0] = clockwise ? 2 * viewbox[1] + viewbox[3] - y : y;
    rotated[1] = clockwise ? x : 2 * viewbox[0] + viewbox[2] - x;
}

void clear(uint32_t color)
{
    frame.fillScreen(color & 0x00ffffffu);
}

void span(uint16_t x, uint16_t y, uint16_t width, uint32_t color)
{
    const int row = y - crop_y;
    if (row < 0 || row >= frame.height()) return;
    const int left = std::max(0, x - crop_x);
    const int right = std::min<int>(frame.width(), x - crop_x + width);
    if (left >= right) return;
    const unsigned alpha = color >> 24;
    if (alpha == 255) {
        frame.drawFastHLine(left, row, right - left, color & 0x00ffffffu);
    } else {
        for (int col = left; col < right; ++col) {
            const uint32_t base = scene_output::rgb888(frame.readPixel(col, row));
            frame.drawPixel(col, row, scene_output::blend_rgb(base, color, alpha * 0x010101u));
        }
    }
}

void deform_crown()
{
    for (const size_t offset : crown_point_offsets) {
        float point[2];
        std::memcpy(point, crown_bytecode + offset, sizeof(point));
        const float x = point[0];
        const float y = point[1];

        // Nearby points follow the same traveling waves. The SVG's
        // 122.5-unit viewBox makes each unit about six pixels on the Tab5.
        point[0] += 1.65f * std::sin(0.048f * y - 3.0f * phase)
                  + 0.75f * std::sin(0.060f * x + 0.033f * y + 5.0f * phase);
        point[1] += 1.35f * std::sin(0.050f * x + 2.0f * phase)
                  + 0.65f * std::sin(0.045f * y - 0.025f * x - 7.0f * phase);
        // Rotate the geometry into the portrait buffer. Horizontal spans
        // then stay contiguous in memory during both drawing and transfer.
        float rotated[2];
        rotate_point(point[0], point[1], rotated);
        std::memcpy(animated_bytecode + offset, rotated, sizeof(rotated));
    }
}

} // namespace

void setup()
{
    auto config = M5.config();
    config.serial_baudrate = 115200;
    config.internal_mic = false;
    config.internal_spk = false;
    M5.begin(config);
    // The USB host may stop reading while the cable is still connected.
    // Never let a full TX buffer stall the animation.
    Serial.setTxTimeoutMs(0);

    auto& display = M5.Display;
    if (display.width() < display.height()) {
        display.setRotation(display.getRotation() + 1);
    }

    // The square viewBox is centered inside the landscape display.
    // Keep the side margins white and update only the square that can move.
    const uint16_t side = display.height();
    clockwise = (display.getRotation() & 3) == 1;
    display.setRotation(0);

    std::memcpy(animated_bytecode, crown_bytecode, sizeof(crown_bytecode));
    std::memcpy(viewbox, crown_bytecode + crown_viewbox_offset, sizeof(viewbox));
    const float rotated_viewbox[] = {viewbox[1], viewbox[0], viewbox[3], viewbox[2]};
    std::memcpy(animated_bytecode + crown_viewbox_offset, rotated_viewbox, sizeof(rotated_viewbox));

    // Keep the original display scale, but transfer only the region reached
    // by the crown. Three viewBox units cover the maximum wave displacement.
    constexpr float cushion = 3.0f;
    float corner_a[2], corner_b[2];
    rotate_point(crown_bounds[0] - cushion, crown_bounds[1] - cushion, corner_a);
    rotate_point(crown_bounds[2] + cushion, crown_bounds[3] + cushion, corner_b);
    const float scale = side / std::max(rotated_viewbox[2], rotated_viewbox[3]);
    int start[2], end[2];
    for (int axis = 0; axis < 2; ++axis) {
        const float offset = (side - rotated_viewbox[axis + 2] * scale) * 0.5f
                           - rotated_viewbox[axis] * scale;
        const float low = std::min(corner_a[axis], corner_b[axis]) * scale + offset;
        const float high = std::max(corner_a[axis], corner_b[axis]) * scale + offset;
        start[axis] = std::max(0, static_cast<int>(std::floor(low)) - 2);
        end[axis] = std::min<int>(side, static_cast<int>(std::ceil(high)) + 2);
    }
    crop_x = start[0];
    crop_y = start[1];
    frame_x = (display.width() - side) / 2 + crop_x;
    frame_y = (display.height() - side) / 2 + crop_y;
    frame.setColorDepth(display.getColorDepth());
    frame.setPsram(true);
    if (!frame.createSprite(end[0] - crop_x, end[1] - crop_y)) {
        Serial.println("KEHMRA: could not allocate crown framebuffer");
        return;
    }

    display.fillScreen(0x00ffffffu);
    video = {side, side, clear, nullptr, span, nullptr};
    last_frame_us = micros();
    fps_window_ms = millis();
}

void loop()
{
    if (!video.width) {
        delay(1000);
        return;
    }

    const uint32_t now_us = micros();
    const uint32_t frame_elapsed_us = now_us - last_frame_us;
    if (frame_elapsed_us < 16667) {
        delay(1);
        return;
    }
    last_frame_us = now_us;
    // The integer harmonics stay continuous when the base phase wraps.
    phase = std::fmod(phase + 0.41e-6f * frame_elapsed_us, 6.2831853f);

    deform_crown();
    const kehmra_status status = kehmra_execute(&video, animated_bytecode, sizeof(animated_bytecode));
    if (status.code != K_OK) {
        Serial.printf("KEHMRA: %s (byte %zu)\n", kehmra_error(status.code), status.offset);
        video.width = 0;
        return;
    }
    const uint32_t raster_done_us = micros();
    frame.pushSprite(frame_x, frame_y);
    M5.Display.waitDMA();
    const uint32_t present_done_us = micros();
    raster_time_us += raster_done_us - now_us;
    present_time_us += present_done_us - raster_done_us;
    ++frames_rendered;

    const uint32_t now_ms = millis();
    const uint32_t elapsed_ms = now_ms - fps_window_ms;
    if (elapsed_ms >= 1000) {
        char report[80];
        const int length = std::snprintf(report, sizeof(report),
                                         "FPS: %.1f | draw: %.1f ms | display: %.1f ms\n",
                                         1000.0 * frames_rendered / elapsed_ms,
                                         0.001 * raster_time_us / frames_rendered,
                                         0.001 * present_time_us / frames_rendered);
        if (length > 0 && length < static_cast<int>(sizeof(report))
            && Serial.availableForWrite() >= length) {
            Serial.write(reinterpret_cast<const uint8_t*>(report), length);
        }
        frames_rendered = 0;
        raster_time_us = 0;
        present_time_us = 0;
        fps_window_ms = now_ms;
    }

    delay(1);
}
