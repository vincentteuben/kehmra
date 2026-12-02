#ifndef KEHMRA_TAB5_FLIGHT_RASTER_H
#define KEHMRA_TAB5_FLIGHT_RASTER_H

#include "render_benchmark.h"
#include "kehmra_profile.h"
#include <algorithm>
#include <cstring>

namespace render_benchmark {

// Record paint order per scanline, build blocks in internal RAM and copy
// each block to PSRAM once.
class RowRaster {
public:
    void bind(uint16_t* pixels) { pixels_ = pixels; }
    void set_solid_fill(bool (*fill)(uint16_t*, uint32_t)) { solid_fill_ = fill; }
    void set_block_copy(bool (*copy)(uint16_t*, uint16_t*, size_t)) { copy_ = copy; }

    void clear(uint32_t color)
    {
        std::fill_n(first_, canvas_height, end);
        used_ = 0;
        background_ = color;
        buffered_ = true;
    }

    void rectangle(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint32_t color)
    {
        if (w == canvas_width && h == canvas_height && (color >> 24) == 255) {
            clear(color);
            return;
        }
        const bool opaque = (color >> 24) == 255;
        if (buffered_ && h <= capacity - used_) {
            for (unsigned row = y; row < unsigned(y) + h; ++row) {
                if (first_[row] == end || (opaque && w == canvas_width)) first_[row] = used_;
                else spans_[last_[row]].next = used_;
                last_[row] = used_;
                spans_[used_++] = {color, x, w, end};
            }
        } else {
            // A more complex frame can overflow the span buffer. Flush the
            // work already recorded and draw the remaining spans directly.
#ifdef KEHMRA_PROFILE
            if (buffered_) ++overflows_;
#endif
            flush();
            uint16_t* row = pixels_ + y * canvas_width + x;
            for (unsigned i = 0; i < h; ++i, row += canvas_width) scene_output::paint_span565(row, w, color);
        }
    }

    void flush()
    {
        if (!buffered_) return;
        KP_BEGIN(flush);
        // A separate hardware fill would write PSRAM twice on a mixed frame.
        if (used_ || !solid_fill_ || !solid_fill_(pixels_, background_)) {
            const uint16_t background = rgb565(background_);
            for (int top = 0; top < canvas_height; top += block_height) {
                for (int line = 0; line < block_height; ++line) {
                    uint16_t* row = block_ + line * canvas_width;
                    const uint16_t first = first_[top + line];
                    if (first == end || spans_[first].width != canvas_width || (spans_[first].color >> 24) != 255) {
                        std::fill_n(row, canvas_width, background);
                    }
                    for (uint16_t at = first; at != end; at = spans_[at].next) {
                        const auto& span = spans_[at];
                        scene_output::paint_span565(row + span.x, span.width, span.color);
                    }
                }
                uint16_t* destination = pixels_ + top * canvas_width;
                if (!copy_ || !copy_(destination, block_, sizeof(block_))) {
                    std::memcpy(destination, block_, sizeof(block_));
                }
            }
        }
        buffered_ = false;
        KP_END(flush);
    }

#ifdef KEHMRA_PROFILE
    void reset_overflows() { overflows_ = 0; }
    unsigned overflows() const { return overflows_; }
#endif

private:
    struct Span { uint32_t color; uint16_t x, width, next; };
    static constexpr uint16_t end = UINT16_MAX;
    static constexpr uint16_t capacity = 16384;
    static constexpr int block_height = 16;
    static_assert(canvas_height % block_height == 0, "Scanline blocks cover the viewport");
    static uint16_t rgb565(uint32_t rgb)
    {
        return ((rgb & 0xf80000u) >> 8) | ((rgb & 0xfc00u) >> 5) | ((rgb & 0xf8u) >> 3);
    }

    uint16_t* pixels_ = nullptr;
    bool (*solid_fill_)(uint16_t*, uint32_t) = nullptr;
    bool (*copy_)(uint16_t*, uint16_t*, size_t) = nullptr;
    uint32_t background_ = 0;
    uint16_t used_ = 0;
    bool buffered_ = false;
#ifdef KEHMRA_PROFILE
    unsigned overflows_ = 0;
#endif
    Span spans_[capacity];
    uint16_t first_[canvas_height], last_[canvas_height];
    alignas(64) uint16_t block_[block_height * canvas_width];
};

} // namespace render_benchmark
#endif
