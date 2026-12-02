#ifdef KEHMRA_TAB5_ATLAS
#include "flight_atlas.h"

#include <Arduino.h>
#include <algorithm>
#include <cstring>
#include <esp_cache.h>
#include <esp_heap_caps.h>
#include <esp_lcd_mipi_dsi.h>
#include <esp_lcd_panel_ops.h>
#include <esp_timer.h>

namespace render_benchmark {
namespace {

constexpr uint16_t background = 0x08a5; // #0d1528 in RGB565.
constexpr size_t cache_line = CONFIG_CACHE_L2_CACHE_LINE_SIZE;
uint16_t* bake_pixels;
int bake_width, bake_height;

uint16_t rgb565(uint32_t color)
{
    return ((color & 0xf80000u) >> 8) | ((color & 0xfc00u) >> 5) | ((color & 0xf8u) >> 3);
}

void bake_rect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint32_t color)
{
    for (unsigned row = y; row < unsigned(y) + h; ++row) {
        scene_output::paint_span565(bake_pixels + row * bake_width + x, w, color);
    }
}

bool IRAM_ATTR give_from_isr(SemaphoreHandle_t signal)
{
    BaseType_t wake = pdFALSE;
    xSemaphoreGiveFromISR(signal, &wake);
    return wake == pdTRUE;
}

} // namespace

bool IRAM_ATTR FlightAtlas::copy_done(esp_lcd_panel_handle_t, esp_lcd_dpi_panel_event_data_t*, void* context)
{
    const auto signal = static_cast<FlightAtlas*>(context)->copied_;
    if (xPortInIsrContext()) return give_from_isr(signal);
    xSemaphoreGive(signal);
    return false;
}

bool IRAM_ATTR FlightAtlas::vsync(esp_lcd_panel_handle_t, esp_lcd_dpi_panel_event_data_t*, void* context)
{
    return give_from_isr(static_cast<FlightAtlas*>(context)->vsync_);
}

bool FlightAtlas::start(esp_lcd_panel_handle_t display, const uint16_t* framebuffer)
{
    if (!display || !framebuffer) return false;
    const auto start_us = esp_timer_get_time();
    blocks_ = static_cast<uint16_t*>(heap_caps_aligned_alloc(
        cache_line, 2 * block_capacity * sizeof(uint16_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_DMA));
    if (!blocks_) return false;
    footer_.pixels = static_cast<uint16_t*>(heap_caps_malloc(
        width * footer_width * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
    if (!footer_.pixels) {
        release();
        return false;
    }

    panels_.resize(atlas_panel_count());
    size_t run_bytes = 0;
    for (size_t i = 0; i < panels_.size(); ++i) {
        auto& panel = panels_[i];
        panel.bounds = atlas_panel_bounds(i);
        const auto& a = panel.bounds;
        // The row compositor assumes the cached panels occupy disjoint rectangles.
        for (size_t j = 0; j < i; ++j) {
            const auto& b = panels_[j].bounds;
            if (a.x < b.x + b.width && b.x < a.x + a.width &&
                a.y < b.y + b.height && b.y < a.y + a.height) {
                release();
                return false;
            }
        }
        bake_width = panel.bounds.width * density;
        bake_height = panel.bounds.height * density;
        bake_pixels = static_cast<uint16_t*>(heap_caps_malloc(
            size_t(bake_width) * bake_height * sizeof(uint16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!bake_pixels) {
            release();
            return false;
        }
        const video_t video{
            uint16_t(bake_width), uint16_t(bake_height),
            [](uint32_t color) { std::fill_n(bake_pixels, size_t(bake_width) * bake_height, rgb565(color)); },
            nullptr,
            [](uint16_t x, uint16_t y, uint16_t w, uint32_t color) { bake_rect(x, y, w, 1, color); },
            bake_rect
        };
        if (!bake_atlas_panel(i, video)) {
            free(bake_pixels);
            release();
            return false;
        }

        panel.columns.resize(bake_width + 1);
        panel.edges.resize(bake_height + 1);
        // Count and encode in row order to read PSRAM sequentially.
        std::vector<uint32_t> cursor(bake_width, 1);
        for (int y = 1; y < bake_height; ++y) {
            const auto* row = bake_pixels + y * bake_width;
            const auto* previous = row - bake_width;
            for (int x = 0; x < bake_width; ++x) cursor[x] += row[x] != previous[x];
        }
        uint32_t count = 0;
        for (int x = 0; x < bake_width; ++x) {
            panel.columns[x] = count;
            count += cursor[x];
            cursor[x] = panel.columns[x];
        }
        panel.columns[bake_width] = count;
        panel.runs = static_cast<Run*>(heap_caps_malloc(count * sizeof(Run), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
        if (!panel.runs) {
            free(bake_pixels);
            release();
            return false;
        }
        for (int y = 1; y < bake_height; ++y) {
            const auto* row = bake_pixels + y * bake_width;
            const auto* previous = row - bake_width;
            for (int x = 0; x < bake_width; ++x) {
                if (row[x] != previous[x]) panel.runs[cursor[x]++] = {uint16_t(y), previous[x]};
            }
        }
        const auto* last = bake_pixels + (bake_height - 1) * bake_width;
        for (int x = 0; x < bake_width; ++x) panel.runs[cursor[x]] = {uint16_t(bake_height), last[x]};
        free(bake_pixels);
        run_bytes += count * sizeof(Run) + panel.columns.size() * sizeof(uint32_t);
        delay(1);
    }
    bake_pixels = nullptr;
    std::sort(panels_.begin(), panels_.end(), [](const Panel& a, const Panel& b) {
        return a.bounds.y < b.bounds.y;
    });

    copied_ = xSemaphoreCreateBinary();
    vsync_ = xSemaphoreCreateBinary();
    if (!copied_ || !vsync_) {
        release();
        return false;
    }
    esp_lcd_dpi_panel_event_callbacks_t callbacks{};
    callbacks.on_color_trans_done = copy_done;
    callbacks.on_vsync = vsync;
    if (esp_lcd_dpi_panel_register_event_callbacks(display, &callbacks, this) != ESP_OK) {
        release();
        return false;
    }
    display_ = display;
    framebuffer_ = framebuffer;
    Serial.printf("Flight atlas ready: %u KiB, %u ms\n", unsigned(run_bytes / 1024),
                  unsigned((esp_timer_get_time() - start_us) / 1000));
    return true;
}

void FlightAtlas::release()
{
    if (display_) {
        const esp_lcd_dpi_panel_event_callbacks_t callbacks{};
        esp_lcd_dpi_panel_register_event_callbacks(display_, &callbacks, nullptr);
    }
    if (copied_) vSemaphoreDelete(copied_);
    if (vsync_) vSemaphoreDelete(vsync_);
    for (auto& panel : panels_) free(panel.runs);
    panels_.clear();
    free(footer_.pixels);
    footer_.pixels = nullptr;
    footer_.ready = false;
    free(blocks_);
    blocks_ = nullptr;
    copied_ = nullptr;
    vsync_ = nullptr;
    display_ = nullptr;
}

void FlightAtlas::Footer::fillRect(int x, int y, int w, int h, uint32_t color)
{
    const int left = height - std::min(height, y + h);
    const int right = height - std::max(footer_top, y);
    if (left >= right) return;
    const uint16_t pixel = rgb565(color);
    for (int row = std::max(0, x); row < std::min(width, x + w); ++row) {
        std::fill_n(pixels + row * footer_width + left, right - left, pixel);
    }
}

uint32_t FlightAtlas::Footer::readPixel(int x, int y)
{
    if (x < 0 || x >= width || y < footer_top || y >= height) return 0;
    return scene_output::rgb888(pixels[x * footer_width + height - 1 - y]);
}

void FlightAtlas::wait_for_copy()
{
    if (!pending_) return;
    const uint32_t start = esp_timer_get_time();
    xSemaphoreTake(copied_, portMAX_DELAY);
    wait_us_ += uint32_t(esp_timer_get_time()) - start;
    pending_ = false;
}

void FlightAtlas::wait_for_vsync()
{
    if (!vsync_available_) return;
    // Discard any retrace from before the first block was ready.
    xSemaphoreTake(vsync_, 0);
    if (xSemaphoreTake(vsync_, pdMS_TO_TICKS(24)) == pdTRUE) {
        if (!synced_) Serial.println("Flight atlas synchronized to panel VSync");
        synced_ = true;
    } else {
        vsync_available_ = false;
        Serial.println("Flight atlas VSync unavailable; DMA continues without synchronization");
    }
}

void FlightAtlas::draw_row(uint16_t* row, int world_x)
{
    int unpainted = canvas_height;
    for (const auto& panel : panels_) {
        const int column = world_x - panel.bounds.x * density;
        if (column < 0 || column >= panel.bounds.width * density ||
            panel.edges.front() == panel.edges.back()) continue;
        const auto* run = panel.runs + panel.columns[column];
        const auto* end = panel.runs + panel.columns[column + 1];
        int right = panel.edges.front();
        std::fill_n(row + right, unpainted - right, background);
        for (; run != end; ++run) {
            const int left = panel.edges[run->end];
            if (left < right) std::fill_n(row + left, right - left, run->rgb);
            right = left;
        }
        unpainted = right;
    }
    std::fill_n(row, unpainted, background);
}

bool FlightAtlas::draw(float left, float top, float units, int x, int y)
{
    const float pixels_per_sample = 1.f / (units * density);
    for (auto& panel : panels_) {
        const float origin = (panel.bounds.y - top) / units - .5f;
        for (unsigned i = 0; i < panel.edges.size(); ++i) {
            const float edge = origin + i * pixels_per_sample;
            const int whole = int(edge);
            panel.edges[i] = canvas_height - std::clamp(whole + (edge > whole), 0, canvas_height);
        }
    }

    const int native_x = height - y - canvas_height;
    // Merge a finished footer into the next VSync-aligned set of strips.
    // This leaves the previous footer visible while all labels are drawn.
    const bool include_footer = footer_.ready && native_x == footer_width && x == 0;
    const int panel_left = include_footer ? 0 : native_x;
    const int row_width = native_x + canvas_height - panel_left;
    wait_us_ = 0;
    static_assert(canvas_width % rows_per_block == 0, "Whole blocks cover the viewport");
    for (int first = 0; first < canvas_width; first += rows_per_block) {
        uint16_t* const block = blocks_ + ((first / rows_per_block) & 1) * block_capacity;
        for (int j = 0; j < rows_per_block; ++j) {
            uint16_t* row = block + j * row_width;
            if (include_footer) {
                std::memcpy(row, footer_.pixels + (first + j) * footer_width, footer_width * sizeof(uint16_t));
                row += footer_width;
            }
            const float sample = density * (left + (first + j + .5f) * units);
            const int column = int(sample);
            draw_row(row, column - (sample < column));
        }
        if (!first) wait_for_vsync();
        wait_for_copy();
        const auto status = esp_lcd_panel_draw_bitmap(display_, panel_left, x + first,
                                                       panel_left + row_width, x + first + rows_per_block, block);
        if (status != ESP_OK) {
            Serial.printf("Flight atlas fallback: %s\n", esp_err_to_name(status));
            release();
            return false;
        }
        pending_ = true;
        const bool verify_footer = include_footer && !footer_verified_;
        const bool verify_viewport = !include_footer && !verified_ &&
            std::any_of(block, block + rows_per_block * row_width, [](uint16_t pixel) { return pixel != background; });
        if (verify_footer || verify_viewport) {
            wait_for_copy();
            const size_t begin = size_t(x + first) * height * sizeof(uint16_t);
            const size_t end = begin + rows_per_block * height * sizeof(uint16_t);
            const size_t aligned = begin & ~(cache_line - 1);
            auto* buffer = reinterpret_cast<uint8_t*>(const_cast<uint16_t*>(framebuffer_));
            const auto sync = esp_cache_msync(buffer + aligned, ((end + cache_line - 1) & ~(cache_line - 1)) - aligned,
                                              ESP_CACHE_MSYNC_FLAG_DIR_M2C);
            if (sync != ESP_OK) {
                Serial.println("Flight atlas fallback: framebuffer readback unavailable");
                release();
                return false;
            }
            for (int row = 0; row < rows_per_block; ++row) {
                if (std::memcmp(framebuffer_ + (x + first + row) * height + panel_left,
                                block + row * row_width, row_width * sizeof(uint16_t)) != 0) {
                    Serial.println("Flight atlas fallback: DMA pixel check failed");
                    release();
                    return false;
                }
            }
            if (verify_footer) {
                footer_verified_ = true;
                Serial.println("Flight footer DMA verified");
            } else {
                verified_ = true;
                Serial.println("Flight atlas DMA verified");
            }
        }
    }
    wait_for_copy();
    if (include_footer) footer_.ready = false;
    record_copy_time(wait_us_ / 1000.0);
    return true;
}

} // namespace render_benchmark
#endif
