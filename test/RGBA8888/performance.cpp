#include "kehmra.h"
#include "memory_display.h"
#include <gtest/gtest.h>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <cstring>

namespace {
using Clock = std::chrono::steady_clock;

// Keep path preparation out of the measured interval, and bound path size.
// Calls are counted only when the operation completes successfully.
template<class Setup, class Call>
void measure(Kehmra& gfx, MemoryDisplay& display, const char* name,
             Setup setup, Call call, unsigned batch = 1)
{
    display.clear(0x000000FFu);
    gfx.reset_view_box();
    gfx.begin_path();
    uint64_t count = 0;
    Clock::duration elapsed = Clock::duration::zero();
    const auto target = std::chrono::duration_cast<Clock::duration>(std::chrono::seconds(1));
    do {
        setup();
        const auto start = Clock::now();
        for (unsigned i = 0; i < batch; ++i)
            call(count + i);
        elapsed += Clock::now() - start;
        ASSERT_EQ(gfx.status(), KehmraStatus::ok) << name;
        ASSERT_FALSE(display.invalid) << name;
        count += batch;
    } while (elapsed < target);
    std::cout << std::left << std::setw(24) << name
              << std::right << std::setw(12) << count << "x" << std::endl;
    EXPECT_GT(count, 0u);
}
}

TEST(RGBA8888, performance)
{
    MemoryDisplay display(64, 64, Display::PixelFormat::RGBA8888);
    ASSERT_FALSE(display.invalid);
    Kehmra gfx(display);
    const auto none = [] {};
    const auto start_path = [&] { gfx.begin_path(); gfx.move_to(8, 8); };
    const auto shape = [&] {
        start_path(); gfx.line_to(55, 12); gfx.line_to(24, 55); gfx.close_path();
    };
    const auto paint = [](uint64_t n) {
        KehmraPaint p;
        p.fill = (n & 1u) ? 0x000000FFu : 0xFFFFFFFFu;
        p.stroke = p.fill; p.stroke_width = 1;
        return p;
    };
    std::cout << "\nRGBA8888 - 64x64 - calls per ~1 second\n";
    measure(gfx, display, "construct + destroy", none, [&](uint64_t) {
        Kehmra instance(display); 
    }, 64);
    volatile KehmraStatus observed = KehmraStatus::ok;
    measure(gfx, display, "status", none, [&](uint64_t) { observed = gfx.status(); }, 256);
    EXPECT_EQ(static_cast<KehmraStatus>(observed), KehmraStatus::ok);
    measure(gfx, display, "begin_path", shape, [&](uint64_t) { gfx.begin_path(); });
    measure(gfx, display, "move_to", [&] { gfx.begin_path(); }, [&](uint64_t) { gfx.move_to(8, 8); });
    measure(gfx, display, "line_to", start_path, [&](uint64_t) { gfx.line_to(59, 49); });
    measure(gfx, display, "quadratic_to", start_path, [&](uint64_t) { gfx.quadratic_to(32, 60, 59, 8); });
    measure(gfx, display, "cubic_to", start_path, [&](uint64_t) { gfx.cubic_to(8, 60, 59, 60, 59, 8); });
    measure(gfx, display, "close_path", [&] { start_path(); gfx.line_to(55, 12); gfx.line_to(24, 55); }, [&](uint64_t) { gfx.close_path(); });
    measure(gfx, display, "draw_path", shape, [&](uint64_t n) { gfx.draw_path(paint(n)); });
    measure(gfx, display, "line", none, [&](uint64_t n) { gfx.line(4, 5, 59, 49, paint(n)); });
    measure(gfx, display, "rect", none, [&](uint64_t n) { gfx.rect(8, 8, 48, 48, paint(n)); });
    measure(gfx, display, "ellipse", none, [&](uint64_t n) { gfx.ellipse(32, 32, 24, 16, paint(n)); });
    measure(gfx, display, "circle", none, [&](uint64_t n) { gfx.circle(32, 32, 24, paint(n)); });
    measure(gfx, display, "view_box", none, [&](uint64_t n) { gfx.view_box(0, 0, (n & 1u) ? 64 : 128, 64); }, 256);
    measure(gfx, display, "reset_view_box", [&] { gfx.view_box(0, 0, 128, 128); }, [&](uint64_t) { gfx.reset_view_box(); });
    const char* svg[] = {
        "<svg viewBox='0 0 64 64'><circle cx='32' cy='32' r='24' fill='white'/></svg>",
        "<svg viewBox='0 0 64 64'><circle cx='32' cy='32' r='24' fill='black'/></svg>"
    };
    measure(gfx, display, "render_svg", none, [&](uint64_t n) {
        const char* xml = svg[n & 1u];
        observed = gfx.render_svg(xml, std::strlen(xml));
    });
    EXPECT_EQ(static_cast<KehmraStatus>(observed), KehmraStatus::ok);
}
