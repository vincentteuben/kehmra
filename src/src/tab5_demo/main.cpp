#include <M5Unified.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

#ifdef KEHMRA_RENDER_BENCHMARK
#include <driver/ppa.h>
#include <esp_async_memcpy.h>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <freertos/semphr.h>
#include <lgfx/v1/platforms/esp32p4/Panel_DSI.hpp>
#include "render_benchmark.h"
#include "flight_raster.h"
#ifdef KEHMRA_TAB5_ATLAS
#include "flight_atlas.h"
#endif
namespace scene = render_benchmark;
#elif defined(KEHMRA_MATCH3)
#include "match3.h"
namespace scene = match3;
#elif defined(KEHMRA_WEIGHT_DEMO)
#include "weight_demo.h"
namespace scene = weight_demo;
#elif defined(KEHMRA_TYPE_DEMO)
#include "type_demo.h"
namespace scene = type_demo;
#else
#include "crown_demo.h"
namespace scene = crown_demo;
#endif

namespace {

class GfxSurface : public scene::Surface {
public:
    explicit GfxSurface(lgfx::LovyanGFX& gfx) : gfx(gfx) {}
    void startWrite() override { gfx.startWrite(); }
    void endWrite() override { gfx.endWrite(); }
    void fillRect(int x, int y, int w, int h, uint32_t color) override { gfx.fillRect(x, y, w, h, color); }
    uint32_t readPixel(int x, int y) override { return scene_output::rgb888(gfx.readPixel(x, y)); }
    void drawFastHLine(int x, int y, int w, uint32_t color) override { gfx.drawFastHLine(x, y, w, color); }
    void drawFastVLine(int x, int y, int h, uint32_t color) override { gfx.drawFastVLine(x, y, h, color); }
    void drawPixel(int x, int y, uint32_t color) override { gfx.drawPixel(x, y, color); }

private:
    lgfx::LovyanGFX& gfx;
};

M5Canvas sprite(&M5.Display);
GfxSurface display_surface(M5.Display);
GfxSurface sprite_surface(sprite);

#ifdef KEHMRA_RENDER_BENCHMARK
uint16_t* logical_canvas;
uint16_t* next_canvas;
uint16_t* native_canvas;
void* panel_pixels;
ppa_client_handle_t rotation_client;
ppa_client_handle_t fill_client;
async_memcpy_handle_t scanline_dma;
SemaphoreHandle_t scanline_done;
bool scanline_verified;
SemaphoreHandle_t rotation_done;
uint32_t rotation_started_us, rotation_duration_us;
bool rotation_pending;
bool rotation_sample_ready;
bool rotation_verified;
scene::RowRaster raster;
const video_t raster_video{
    scene::canvas_width, scene::canvas_height,
    [](uint32_t color) { raster.clear(color); }, nullptr,
    [](uint16_t x, uint16_t y, uint16_t w, uint32_t color) { raster.rectangle(x, y, w, 1, color); },
    [](uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint32_t color) {
        raster.rectangle(x, y, w, h, color);
    }
};
constexpr int landscape_rotation = 1;
#ifdef KEHMRA_TAB5_ATLAS
scene::FlightAtlas atlas;
struct DsiPanelAccess : lgfx::Panel_DSI {
    static esp_lcd_panel_handle_t handle(lgfx::Panel_DSI& panel)
    {
        return panel.*(&DsiPanelAccess::_disp_panel_handle);
    }
};

void setup_atlas()
{
    if (!panel_pixels) return;
    auto& panel = *static_cast<lgfx::Panel_DSI*>(M5.Display.getPanel());
    if (!atlas.start(DsiPanelAccess::handle(panel), static_cast<const uint16_t*>(panel_pixels))) {
        Serial.println("Flight atlas unavailable, using live vectors");
        return;
    }
    scene::set_atlas_view([](float left, float top, float units, int x, int y) {
        return atlas.draw(left, top, units, x, y);
    }, atlas.footer());
}
#endif
constexpr int tile_side = 16;
constexpr size_t canvas_bytes = scene::canvas_width * scene::canvas_height * sizeof(uint16_t);
constexpr size_t panel_bytes = scene::width * scene::height * sizeof(uint16_t);
constexpr size_t cache_line = CONFIG_CACHE_L2_CACHE_LINE_SIZE;
static_assert(scene::canvas_width % tile_side == 0 && scene::canvas_height % tile_side == 0,
              "The native transfer uses whole tiles");

bool verify_rotation(int x, int y)
{
    const auto* panel = static_cast<const uint16_t*>(panel_pixels);
    for (int sy = 17; sy < scene::canvas_height; sy += 61) {
        for (int sx = 23; sx < scene::canvas_width; sx += 97) {
            const int native_x = scene::height - 1 - (y + sy);
            const int native_y = x + sx;
            if (panel[native_y * scene::height + native_x] !=
                logical_canvas[sy * scene::canvas_width + sx]) return false;
        }
    }
    return true;
}

bool IRAM_ATTR finish_rotation(ppa_client_handle_t, ppa_event_data_t*, void*)
{
    rotation_duration_us = static_cast<uint32_t>(esp_timer_get_time()) - rotation_started_us;
    BaseType_t wake = pdFALSE;
    xSemaphoreGiveFromISR(rotation_done, &wake);
    return wake == pdTRUE;
}

void enable_rotation_pipeline()
{
    rotation_done = xSemaphoreCreateBinary();
    if (!rotation_done) return;
    next_canvas = static_cast<uint16_t*>(heap_caps_aligned_alloc(
        cache_line, canvas_bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    ppa_event_callbacks_t callbacks{};
    callbacks.on_trans_done = finish_rotation;
    if (next_canvas && ppa_client_register_event_callbacks(rotation_client, &callbacks) == ESP_OK) {
        return;
    }
    heap_caps_free(next_canvas);
    next_canvas = nullptr;
    vSemaphoreDelete(rotation_done);
    rotation_done = nullptr;
}

void sync_rotation()
{
    if (!rotation_pending) return;
    xSemaphoreTake(rotation_done, portMAX_DELAY);
    rotation_pending = false;
    rotation_sample_ready = true;
}

bool rotate_into_panel(int x, int y)
{
    if (!rotation_client || !panel_pixels) return false;
    sync_rotation();
    if (rotation_sample_ready) {
        scene::record_copy_time(rotation_duration_us / 1000.0);
        rotation_sample_ready = false;
    }
    ppa_srm_oper_config_t frame{};
    frame.in.buffer = logical_canvas;
    frame.in.pic_w = frame.in.block_w = scene::canvas_width;
    frame.in.pic_h = frame.in.block_h = scene::canvas_height;
    frame.in.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
    frame.out.buffer = panel_pixels;
    frame.out.buffer_size = panel_bytes;
    frame.out.pic_w = scene::height;
    frame.out.pic_h = scene::width;
    frame.out.block_offset_x = scene::height - y - scene::canvas_height;
    frame.out.block_offset_y = x;
    frame.out.srm_cm = PPA_SRM_COLOR_MODE_RGB565;
    frame.rotation_angle = PPA_SRM_ROTATION_ANGLE_270;
    frame.scale_x = frame.scale_y = 1;
    frame.mode = next_canvas ? PPA_TRANS_MODE_NON_BLOCKING : PPA_TRANS_MODE_BLOCKING;
    rotation_started_us = static_cast<uint32_t>(esp_timer_get_time());
    const esp_err_t result = ppa_do_scale_rotate_mirror(rotation_client, &frame);
    if (result == ESP_OK && (rotation_verified || verify_rotation(x, y))) {
        if (!rotation_verified) {
            rotation_verified = true;
            enable_rotation_pipeline();
            Serial.println(next_canvas ? "PPA rotation verified, pipelined" : "PPA rotation verified");
        } else if (next_canvas) {
            // PPA owns the submitted buffer until the completion callback.
            // Render the next frame into the other buffer in the meantime.
            rotation_pending = true;
            std::swap(logical_canvas, next_canvas);
            raster.bind(logical_canvas);
        }
        return true;
    }
    Serial.printf("PPA rotation fallback: %s\n",
                  result == ESP_OK ? "pixel check failed" : esp_err_to_name(result));
    ppa_unregister_client(rotation_client);
    rotation_client = nullptr;
    if (rotation_done) {
        heap_caps_free(next_canvas);
        next_canvas = nullptr;
        vSemaphoreDelete(rotation_done);
        rotation_done = nullptr;
    }
    return false;
}

void rotate_in_software()
{
    // Transpose tiles in internal RAM. Both the PSRAM writes and the
    // final MIPI framebuffer copy then run over contiguous scanlines.
    uint16_t tile[tile_side][tile_side];
    for (int sy = 0; sy < scene::canvas_height; sy += tile_side) {
        for (int sx = 0; sx < scene::canvas_width; sx += tile_side) {
            for (int row = 0; row < tile_side; ++row) {
                std::memcpy(tile[row], logical_canvas + (sy + row) * scene::canvas_width + sx,
                            sizeof(tile[row]));
            }
            for (int column = 0; column < tile_side; ++column) {
                auto* out = native_canvas + (sx + column) * scene::canvas_height
                          + scene::canvas_height - sy - tile_side;
                for (int row = 0; row < tile_side; ++row) {
                    out[row] = tile[tile_side - 1 - row][column];
                }
            }
        }
    }
}

esp_err_t fill_with_ppa(uint16_t* pixels, int x, int y, int w, int h, uint32_t color)
{
    ppa_fill_oper_config_t frame{};
    frame.out.buffer = pixels;
    frame.out.buffer_size = canvas_bytes;
    frame.out.pic_w = scene::canvas_width;
    frame.out.pic_h = scene::canvas_height;
    frame.out.block_offset_x = x;
    frame.out.block_offset_y = y;
    frame.out.fill_cm = PPA_FILL_COLOR_MODE_RGB565;
    frame.fill_block_w = w;
    frame.fill_block_h = h;
    frame.fill_argb_color.val = color;
    frame.mode = PPA_TRANS_MODE_BLOCKING;
    return ppa_do_fill(fill_client, &frame);
}

bool fill_solid_canvas(uint16_t* pixels, uint32_t color)
{
    return fill_with_ppa(pixels, 0, 0, scene::canvas_width, scene::canvas_height, color) == ESP_OK;
}

bool IRAM_ATTR finish_scanline_copy(async_memcpy_handle_t, async_memcpy_event_t*, void*)
{
    BaseType_t wake = pdFALSE;
    xSemaphoreGiveFromISR(scanline_done, &wake);
    return wake == pdTRUE;
}

bool copy_scanlines(uint16_t* destination, uint16_t* source, size_t bytes)
{
    const auto result = esp_async_memcpy(scanline_dma, destination, source, bytes,
                                        finish_scanline_copy, nullptr);
    if (result == ESP_OK) {
        xSemaphoreTake(scanline_done, portMAX_DELAY);
        if (scanline_verified) return true;
        if (std::memcmp(destination, source, bytes) == 0) {
            scanline_verified = true;
            return true;
        }
    }
    raster.set_block_copy(nullptr);
    esp_async_memcpy_uninstall(scanline_dma);
    vSemaphoreDelete(scanline_done);
    scanline_dma = nullptr;
    scanline_done = nullptr;
    Serial.printf("Scanline DMA fallback: %s\n", result == ESP_OK ? "pixel check failed" : esp_err_to_name(result));
    return false;
}

void setup_scanline_dma()
{
    scanline_done = xSemaphoreCreateBinary();
    if (!scanline_done) return;
    async_memcpy_config_t config{};
    config.backlog = 32;
    config.dma_burst_size = cache_line;
    if (esp_async_memcpy_install_gdma_axi(&config, &scanline_dma) == ESP_OK) {
        raster.set_block_copy(copy_scanlines);
    } else {
        vSemaphoreDelete(scanline_done);
        scanline_done = nullptr;
    }
}

void setup_benchmark_transfer()
{
    // The Tab5 DSI panel and the PPA can share the native RGB565 framebuffer.
    // Retain a software path for panels without a suitable display buffer.
    if (M5.getBoard() != m5gfx::board_t::board_M5Tab5) return;
    auto* panel = static_cast<lgfx::Panel_DSI*>(M5.Display.getPanel());
    if (!panel) return;
    panel_pixels = panel->config_detail().buffer;
    if (!panel_pixels || reinterpret_cast<uintptr_t>(panel_pixels) % cache_line != 0) return;
    ppa_client_config_t config{};
    config.oper_type = PPA_OPERATION_SRM;
    config.data_burst_length = PPA_DATA_BURST_LENGTH_64;
    if (ppa_register_client(&config, &rotation_client) != ESP_OK) {
        rotation_client = nullptr;
    }
    config.oper_type = PPA_OPERATION_FILL;
    if (ppa_register_client(&config, &fill_client) == ESP_OK) raster.set_solid_fill(fill_solid_canvas);
    setup_scanline_dma();
}

#ifdef KEHMRA_PROFILE
void profile_fill()
{
    if (!fill_client) {
        Serial.println("PROFILE PPA fill client unavailable");
        return;
    }

    sync_rotation();
    constexpr uint32_t color = 0xff2456abu;
    constexpr uint16_t expected = 0x22b5;
    constexpr unsigned samples = 12;
    for (const int w : {128, 512, scene::canvas_width}) {
        const int h = w == scene::canvas_width ? scene::canvas_height : w / 2;
        const int x = (scene::canvas_width - w) / 2, y = (scene::canvas_height - h) / 2;
        std::fill_n(logical_canvas, canvas_bytes / sizeof(uint16_t), 0);
        const int64_t start = esp_timer_get_time();
        esp_err_t result = ESP_OK;
        for (unsigned i = 0; i < samples && result == ESP_OK; ++i) {
            result = fill_with_ppa(logical_canvas, x, y, w, h, color);
        }
        const double hardware = (esp_timer_get_time() - start) / (1000.0 * samples);
        bool matches = result == ESP_OK;
        for (int row = 0; row < scene::canvas_height && matches; ++row) {
            const auto* pixels = logical_canvas + row * scene::canvas_width;
            for (int col = 0; col < scene::canvas_width && matches; ++col) {
                const bool inside = row >= y && row < y + h && col >= x && col < x + w;
                matches = pixels[col] == (inside ? expected : 0);
            }
        }

        // The profiler compares direct CPU and PPA fills to the same PSRAM buffer.
        // RowRaster normally folds clears/fills into the final scanline write.
        const int64_t cpu_start = esp_timer_get_time();
        for (unsigned i = 0; i < samples; ++i) {
            for (int row = y; row < y + h; ++row) {
                std::fill_n(logical_canvas + row * scene::canvas_width + x, w, expected);
            }
            // Keep each iteration observable without adding a full cache flush.
            asm volatile("" : : "r"(logical_canvas) : "memory");
        }
        const double cpu = (esp_timer_get_time() - cpu_start) / (1000.0 * samples);
        const char* verification = result != ESP_OK ? esp_err_to_name(result)
                                 : matches ? "pixels verified" : "pixel mismatch";
        Serial.printf("PROFILE Fill %dx%d | CPU %.3f ms | PPA %.3f ms | %s\n",
                      w, h, cpu, hardware, verification);
    }
    for (const bool hardware : {false, true}) {
        raster.set_solid_fill(hardware ? fill_solid_canvas : nullptr);
        const auto start = esp_timer_get_time();
        for (unsigned i = 0; i < samples; ++i) {
            raster.clear(i % 2 ? color : 0xff000000u);
            raster.flush();
        }
        const double elapsed = (esp_timer_get_time() - start) / (1000.0 * samples);
        const bool matches = std::all_of(logical_canvas, logical_canvas + canvas_bytes / sizeof(uint16_t),
                                         [expected](uint16_t pixel) { return pixel == expected; });
        Serial.printf("PROFILE Deferred clear %s | %.3f ms | %s\n",
                      hardware ? "PPA" : scanline_verified ? "scanline DMA" : "CPU",
                      elapsed, matches ? "pixels verified" : "pixel mismatch");
    }
}
#endif
#endif

void present_canvas(int x, int y)
{
#ifdef KEHMRA_RENDER_BENCHMARK
    if (rotate_into_panel(x, y)) return;
    rotate_in_software();
    M5.Display.setRotation(0);
    sprite.pushSprite(scene::height - y - scene::canvas_height, x);
    M5.Display.waitDMA();
    M5.Display.setRotation(landscape_rotation);
#else
    sprite.pushSprite(x, y);
    M5.Display.waitDMA();
#endif
}

scene::Output output{display_surface, sprite_surface, nullptr, present_canvas, ps_malloc};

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
        const int px = scene::portrait ? point.x : point.y;
        const int py = scene::portrait ? point.y : scene::height - 1 - point.x;
        if (px < 0 || px >= scene::width || py < 0 || py >= scene::height) continue;
        const uint8_t id = point.id;
        auto& contact = contacts[id];
        const auto x = static_cast<uint16_t>(px);
        const auto y = static_cast<uint16_t>(py);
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

const touch_t touch{scene::width, scene::height, nullptr, read_touch};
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
    sprite.setColorDepth(M5.Display.getColorDepth());
    sprite.setPsram(true);
#ifdef KEHMRA_RENDER_BENCHMARK
    M5.Display.setRotation(landscape_rotation);
    logical_canvas = static_cast<uint16_t*>(heap_caps_aligned_alloc(
        cache_line, canvas_bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    native_canvas = static_cast<uint16_t*>(sprite.createSprite(scene::canvas_height, scene::canvas_width));
    output.canvas_pixels = native_canvas ? logical_canvas : nullptr;
    setup_benchmark_transfer();
    raster.bind(logical_canvas);
    scene::set_raster_target(raster_video, [] { raster.flush(); }, sync_rotation);
#else
    M5.Display.setRotation(0);
    output.canvas_pixels = static_cast<uint16_t*>(sprite.createSprite(scene::canvas_side,
                                                                     scene::canvas_side));
#endif
    ready = output.canvas_pixels && scene::start(output);
#ifdef KEHMRA_TAB5_ATLAS
    if (ready) setup_atlas();
#endif
    if (!ready) {
        Serial.println("KEHMRA scene: initialization failed");
    }
    previous_us = micros();
    fps_start_ms = millis();
}

void loop()
{
#if defined(KEHMRA_RENDER_BENCHMARK) && defined(KEHMRA_PROFILE)
    static bool first = true;
    bool requested = false;
    while (Serial.available()) requested |= Serial.read() == 'p';
    if (ready && ((first && millis() >= 4000) || requested)) {
        first = false;
        Serial.setTxTimeoutMs(1000);
        raster.reset_overflows();
        scene::run_profile([](const char* line) { Serial.print(line); });
        Serial.printf("PROFILE scanline-buffer overflows: %u\n", raster.overflows());
        Serial.printf("PROFILE scanline transfer: %s\n", scanline_verified ? "AXI GDMA verified" : "CPU");
        profile_fill();
        Serial.println("PROFILE Tab5 complete");
        Serial.setTxTimeoutMs(0);
        previous_us = micros();
    }
#endif
    const uint32_t now_us = micros();
    const uint32_t dt = now_us - previous_us;
#ifdef KEHMRA_RENDER_BENCHMARK
    if (!ready) {
#else
    if (!ready || dt < 16667) {
#endif
        delay(1);
        return;
    }
    previous_us = now_us;
    elapsed_us += dt;
#ifndef KEHMRA_RENDER_BENCHMARK
    poll_touch();
#endif
    scene::render(elapsed_us, touch);
#ifdef KEHMRA_RENDER_BENCHMARK
    char report[160];
    const int length = scene::read_report(report, sizeof(report));
    if (length > 0 && length < static_cast<int>(sizeof(report))
        && Serial.availableForWrite() >= length) {
        Serial.write(reinterpret_cast<const uint8_t*>(report), length);
    }
#else
    ++frames;
    const uint32_t now_ms = millis();
    const uint32_t duration = now_ms - fps_start_ms;
    if (duration >= 1000) {
        char report[64];
#ifdef KEHMRA_MATCH3
        const int length = std::snprintf(report, sizeof(report), "Match-3 FPS: %.1f\n",
                                         frames * 1000.0 / duration);
#elif defined(KEHMRA_TYPE_DEMO)
        const int length = std::snprintf(report, sizeof(report), "Type demo running\n");
#else
        const int length = std::snprintf(report, sizeof(report), "Demo FPS: %.1f | pulses: %u\n",
                                         frames * 1000.0 / duration, scene::pulse_count());
#endif
        if (length > 0 && length < static_cast<int>(sizeof(report))
            && Serial.availableForWrite() >= length) {
            Serial.write(reinterpret_cast<const uint8_t*>(report), length);
        }
        fps_start_ms = now_ms;
        frames = 0;
    }
#endif
    delay(1);
}
