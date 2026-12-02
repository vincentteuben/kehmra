#include <M5Unified.h>

#include <cstdio>

#include "crown_demo.h"

namespace {

class GfxSurface : public crown_demo::Surface {
public:
    explicit GfxSurface(lgfx::LovyanGFX& gfx) : gfx(gfx) {}
    void startWrite() override { gfx.startWrite(); }
    void endWrite() override { gfx.endWrite(); }
    void fillRect(int x, int y, int w, int h, uint32_t color) override { gfx.fillRect(x, y, w, h, color); }
    void drawFastHLine(int x, int y, int w, uint32_t color) override { gfx.drawFastHLine(x, y, w, color); }
    void drawFastVLine(int x, int y, int h, uint32_t color) override { gfx.drawFastVLine(x, y, h, color); }
    void drawPixel(int x, int y, uint32_t color) override { gfx.drawPixel(x, y, color); }

private:
    lgfx::LovyanGFX& gfx;
};

M5Canvas sprite(&M5.Display);
GfxSurface display_surface(M5.Display);
GfxSurface sprite_surface(sprite);

void present_canvas(int x, int y)
{
    sprite.pushSprite(x, y);
    M5.Display.waitDMA();
}

crown_demo::Output output{display_surface, sprite_surface, nullptr, present_canvas, ps_malloc};

constexpr int max_touches = 5;
struct Contact {
    bool active;
    touch_event_t event;
};
Contact contacts[256];
uint8_t active_ids[max_touches];
size_t active_count;
touch_event_t touch_events[max_touches * 2];
size_t event_count, event_index;

void poll_touch()
{
    m5gfx::touch_point_t points[max_touches];
    const size_t count = M5.Display.getTouch(points, max_touches);
    event_index = event_count = 0;
    for (size_t i = 0; i < active_count; ++i) {
        const uint8_t id = active_ids[i];
        auto& contact = contacts[id];
        bool present = false;
        for (size_t j = 0; j < count; ++j) {
            present = present || points[j].id == id;
        }
        if (!present) {
            contact.event.type = TOUCH_UP;
            touch_events[event_count++] = contact.event;
            contact.active = false;
        }
    }
    active_count = 0;
    for (size_t i = 0; i < count; ++i) {
        const auto& point = points[i];
        if (point.x < 0 || point.x >= crown_demo::height ||
            point.y < 0 || point.y >= crown_demo::width) continue;
        const uint8_t id = point.id;
        auto& contact = contacts[id];
        const auto x = static_cast<uint16_t>(point.y);
        const auto y = static_cast<uint16_t>(crown_demo::height - 1 - point.x);
        if (!contact.active || contact.event.x != x || contact.event.y != y) {
            contact.event = {contact.active ? TOUCH_MOVE : TOUCH_DOWN, id, x, y};
            touch_events[event_count++] = contact.event;
        }
        contact.active = true;
        active_ids[active_count++] = id;
    }
}

bool read_touch(void*, touch_event_t* event)
{
    if (event_index == event_count) return false;
    *event = touch_events[event_index++];
    return true;
}

const touch_t touch{crown_demo::width, crown_demo::height, nullptr, read_touch};
uint64_t elapsed_us;
uint32_t previous_us, fps_start_ms;
unsigned frames;
bool ready;

} // namespace

void setup()
{
    auto config = M5.config();
    config.serial_baudrate = 115200;
    config.internal_mic = false;
    config.internal_spk = false;
    M5.begin(config);
    Serial.setTxTimeoutMs(0);
    M5.Display.setRotation(0);
    sprite.setColorDepth(M5.Display.getColorDepth());
    sprite.setPsram(true);
    output.canvas_pixels = static_cast<uint16_t*>(sprite.createSprite(crown_demo::canvas_side,
                                                                     crown_demo::canvas_side));
    ready = output.canvas_pixels && crown_demo::start(output);
    if (!ready) {
        Serial.println("KEHMRA demo: initialization failed");
    }
    previous_us = micros();
    fps_start_ms = millis();
}

void loop()
{
    const uint32_t now_us = micros();
    const uint32_t dt = now_us - previous_us;
    if (!ready || dt < 16667) {
        delay(1);
        return;
    }
    previous_us = now_us;
    elapsed_us += dt;
    poll_touch();
    crown_demo::render(elapsed_us, touch);
    ++frames;
    const uint32_t now_ms = millis();
    const uint32_t duration = now_ms - fps_start_ms;
    if (duration >= 1000) {
        char report[64];
        const int length = std::snprintf(report, sizeof(report), "Demo FPS: %.1f | pulses: %u\n",
                                         frames * 1000.0 / duration, crown_demo::pulse_count());
        if (length > 0 && length < static_cast<int>(sizeof(report))
            && Serial.availableForWrite() >= length) {
            Serial.write(reinterpret_cast<const uint8_t*>(report), length);
        }
        fps_start_ms = now_ms;
        frames = 0;
    }
    delay(1);
}
