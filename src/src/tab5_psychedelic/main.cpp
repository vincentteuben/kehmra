#include <M5Unified.h>
#include <esp_cache.h>
#include <esp_lcd_panel_ops.h>
#include <esp_timer.h>
#include <freertos/semphr.h>
#include <lgfx/v1/platforms/esp32p4/Panel_DSI.hpp>
#include <cstdio>
#include <cstring>

#include "pattern.h"

namespace {

using psychedelic::width;
using psychedelic::height;
constexpr int strip_rows = 32;
constexpr int row_words = width / 2;
static_assert(height % strip_rows == 0 && strip_rows % 2 == 0, "Whole strips of duplicated rows");

struct DsiPanelAccess : lgfx::Panel_DSI {
    static esp_lcd_panel_handle_t get(lgfx::Panel_DSI& panel)
    {
        return panel.*(&DsiPanelAccess::_disp_panel_handle);
    }
};

psychedelic::Pattern pattern;
alignas(64) uint32_t strips[2][strip_rows * row_words];
esp_lcd_panel_handle_t panel;
const void* framebuffer;
SemaphoreHandle_t copied, retrace;
bool ready, pending, verified, sync_enabled = true, sync_logged;
int64_t start_us, report_us;
unsigned frames;

bool IRAM_ATTR give(SemaphoreHandle_t signal)
{
    BaseType_t wake = pdFALSE;
    xSemaphoreGiveFromISR(signal, &wake);
    return wake == pdTRUE;
}

bool IRAM_ATTR copy_done(esp_lcd_panel_handle_t, esp_lcd_dpi_panel_event_data_t*, void*)
{
    if (xPortInIsrContext()) return give(copied);
    xSemaphoreGive(copied);
    return false;
}

bool IRAM_ATTR vsync(esp_lcd_panel_handle_t, esp_lcd_dpi_panel_event_data_t*, void*)
{
    return give(retrace);
}

void wait_for_copy()
{
    if (!pending) return;
    xSemaphoreTake(copied, portMAX_DELAY);
    pending = false;
}

bool draw_frame(uint32_t time_ms)
{
    pattern.frame(time_ms);
    for (int y = 0; y < height; y += strip_rows) {
        auto* strip = strips[(y / strip_rows) % 2];
        for (int row = 0; row < strip_rows; row += 2) {
            auto* pixels = strip + row * row_words;
            pattern.row(pixels, y + row);
            std::memcpy(pixels + row_words, pixels, row_words * sizeof(uint32_t));
        }
        if (y == 0 && sync_enabled) {
            xSemaphoreTake(retrace, 0);
            sync_enabled = xSemaphoreTake(retrace, pdMS_TO_TICKS(24)) == pdTRUE;
            if (!sync_logged || !sync_enabled) {
                Serial.println(sync_enabled ? "Prismatic Drift: panel VSync locked" : "Prismatic Drift: VSync unavailable");
                sync_logged = true;
            }
        }
        wait_for_copy();
        const auto status = esp_lcd_panel_draw_bitmap(panel, 0, y, width, y + strip_rows, strip);
        if (status != ESP_OK) {
            Serial.printf("Prismatic Drift: DMA failed (%s)\n", esp_err_to_name(status));
            return false;
        }
        pending = true;
        if (!verified) {
            wait_for_copy();
            if (esp_cache_msync(const_cast<void*>(framebuffer), sizeof(strips[0]), ESP_CACHE_MSYNC_FLAG_DIR_M2C) != ESP_OK ||
                std::memcmp(framebuffer, strip, sizeof(strips[0])) != 0) {
                Serial.println("Prismatic Drift: framebuffer verification failed");
                return false;
            }
            verified = true;
            Serial.println("Prismatic Drift: DMA pixels verified");
        }
    }
    wait_for_copy();
    return true;
}

} // namespace

void setup()
{
    auto config = M5.config();
    config.serial_baudrate = 115200;
    config.internal_mic = false;
    config.internal_spk = false;
    M5.begin(config);
    Serial.setTxTimeoutMs(0);
    if (M5.getBoard() != m5gfx::board_t::board_M5Tab5 || !M5.Display.getPanel()) return;
    auto& dsi = *static_cast<lgfx::Panel_DSI*>(M5.Display.getPanel());
    panel = DsiPanelAccess::get(dsi);
    framebuffer = dsi.config_detail().buffer;
    if (!panel || !framebuffer) return;
    copied = xSemaphoreCreateBinary();
    retrace = xSemaphoreCreateBinary();
    if (!copied || !retrace) return;
    esp_lcd_dpi_panel_event_callbacks_t callbacks{};
    callbacks.on_color_trans_done = copy_done;
    callbacks.on_vsync = vsync;
    if (esp_lcd_dpi_panel_register_event_callbacks(panel, &callbacks, nullptr) != ESP_OK) return;
    pattern.start();
    start_us = report_us = esp_timer_get_time();
    ready = true;
}

void loop()
{
    if (!ready) {
        delay(1000);
        return;
    }
    const int64_t frame_start = esp_timer_get_time();
    ready = draw_frame(uint32_t((frame_start - start_us) / 1000));
    if (!ready) return;
    ++frames;
    const int64_t now = esp_timer_get_time();
    if (now - report_us >= 1000000) {
        char report[96];
        const int count = std::snprintf(report, sizeof(report), "Prismatic Drift: %.1f FPS | %s\n",
                                        frames * 1000000.0 / (now - report_us), sync_enabled ? "VSync" : "free-running");
        if (count > 0 && count < int(sizeof(report)) && Serial.availableForWrite() >= count) {
            Serial.write(reinterpret_cast<const uint8_t*>(report), count);
        }
        frames = 0;
        report_us = now;
    }
    delay(1);
}
