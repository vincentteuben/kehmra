#pragma once

#include "render_benchmark.h"
#include <esp_lcd_mipi_dsi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <vector>

namespace render_benchmark {

// Each panel is rasterized once at boot. Store vertical runs in world space
// so the camera can resample them directly in the panel's native orientation.
class FlightAtlas {
public:
    bool start(esp_lcd_panel_handle_t display, const uint16_t* framebuffer);
    bool draw(float left, float top, float units, int x, int y);

private:
    static constexpr int density = 2;
    static constexpr int rows_per_block = 32;
    struct Run { uint16_t end, rgb; };
    struct Panel {
        PanelBounds bounds;
        std::vector<uint32_t> columns;
        std::vector<uint16_t> edges;
        Run* runs = nullptr;
    };

    void release();
    void wait_for_copy();
    void wait_for_vsync();
    void draw_row(uint16_t* row, int world_x);
    static bool copy_done(esp_lcd_panel_handle_t, esp_lcd_dpi_panel_event_data_t*, void*);
    static bool vsync(esp_lcd_panel_handle_t, esp_lcd_dpi_panel_event_data_t*, void*);

    std::vector<Panel> panels_;
    esp_lcd_panel_handle_t display_ = nullptr;
    const uint16_t* framebuffer_ = nullptr;
    SemaphoreHandle_t copied_ = nullptr;
    SemaphoreHandle_t vsync_ = nullptr;
    uint16_t* blocks_ = nullptr;
    uint32_t wait_us_ = 0;
    bool pending_ = false;
    bool verified_ = false;
    bool synced_ = false;
    bool vsync_available_ = true;
};

} // namespace render_benchmark
