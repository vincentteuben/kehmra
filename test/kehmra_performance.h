#include "kehmra.h"
#include "memory_display.h"
#pragma once
#include <chrono>
#include <cstring>

namespace kehmra_benchmark {
using Clock = std::chrono::steady_clock;

// Keep path preparation out of the measured interval, and bound path size.
// Calls are counted only when the operation completes successfully.
template<class Setup, class Call, class Report>
bool measure(Kehmra& gfx, MemoryDisplay& display, const char* name,
             Setup setup, Call call, Report& report, unsigned batch = 1)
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
        if (gfx.status() != KehmraStatus::ok || display.invalid) return false;
        count += batch;
    } while (elapsed < target);
    report(name, count);
    return count > 0;
}

template<class Report>
bool run(Report report)
{
    MemoryDisplay display(64, 64, Display::PixelFormat::RGBA8888);
    if (display.invalid) return false;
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
    bool passed = true;
    const auto benchmark = [&](const char* name, auto setup, auto call, unsigned batch = 1) {
        passed = measure(gfx, display, name, setup, call, report, batch) && passed;
    };
    benchmark("construct + destroy", none, [&](uint64_t) {
        Kehmra instance(display); 
    }, 64);
    volatile KehmraStatus observed = KehmraStatus::ok;
    benchmark("status", none, [&](uint64_t) { observed = gfx.status(); }, 256);
    passed = (observed == KehmraStatus::ok) && passed;
    benchmark("begin_path", shape, [&](uint64_t) { gfx.begin_path(); });
    benchmark("move_to", [&] { gfx.begin_path(); }, [&](uint64_t) { gfx.move_to(8, 8); });
    benchmark("line_to", start_path, [&](uint64_t) { gfx.line_to(59, 49); });
    benchmark("quadratic_to", start_path, [&](uint64_t) { gfx.quadratic_to(32, 60, 59, 8); });
    benchmark("cubic_to", start_path, [&](uint64_t) { gfx.cubic_to(8, 60, 59, 60, 59, 8); });
    benchmark("close_path", [&] { start_path(); gfx.line_to(55, 12); gfx.line_to(24, 55); }, [&](uint64_t) { gfx.close_path(); });
    benchmark("draw_path", shape, [&](uint64_t n) { gfx.draw_path(paint(n)); });
    benchmark("line", none, [&](uint64_t n) { gfx.line(4, 5, 59, 49, paint(n)); });
    benchmark("rect", none, [&](uint64_t n) { gfx.rect(8, 8, 48, 48, paint(n)); });
    benchmark("ellipse", none, [&](uint64_t n) { gfx.ellipse(32, 32, 24, 16, paint(n)); });
    benchmark("circle", none, [&](uint64_t n) { gfx.circle(32, 32, 24, paint(n)); });
    benchmark("view_box", none, [&](uint64_t n) { gfx.view_box(0, 0, (n & 1u) ? 64 : 128, 64); }, 256);
    benchmark("reset_view_box", [&] { gfx.view_box(0, 0, 128, 128); }, [&](uint64_t) { gfx.reset_view_box(); });
    const char* svg[] = {
        "<svg viewBox='0 0 64 64'><circle cx='32' cy='32' r='24' fill='white'/></svg>",
        "<svg viewBox='0 0 64 64'><circle cx='32' cy='32' r='24' fill='black'/></svg>"
    };
    benchmark("render_svg", none, [&](uint64_t n) {
        const char* xml = svg[n & 1u];
        observed = gfx.render_svg(xml, std::strlen(xml));
    });
    passed = (observed == KehmraStatus::ok) && passed;
    return passed;
}
} // namespace kehmra_benchmark
