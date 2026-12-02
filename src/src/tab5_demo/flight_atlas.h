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
    Surface& footer() { return footer_; }

private:
    static constexpr int density = 2;
    static constexpr int rows_per_block = 32;
    static constexpr int footer_width = height - footer_top; // Native orientation.
    static constexpr int block_capacity = rows_per_block * (canvas_height + footer_width);

    struct Footer : Surface {
        void fillRect(int x, int y, int w, int h, uint32_t color) override;
        uint32_t readPixel(int x, int y) override;
        void endWrite() override { ready = true; }
        uint16_t* pixels = nullptr;
        bool ready = false;
    };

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
    Footer footer_;
    esp_lcd_panel_handle_t display_ = nullptr;
    const uint16_t* framebuffer_ = nullptr;
    SemaphoreHandle_t copied_ = nullptr;
    SemaphoreHandle_t vsync_ = nullptr;
    uint16_t* blocks_ = nullptr;
    uint32_t wait_us_ = 0;
    bool pending_ = false;
    bool verified_ = false;
    bool footer_verified_ = false;
    bool synced_ = false;
    bool vsync_available_ = true;
};

} // namespace render_benchmark
