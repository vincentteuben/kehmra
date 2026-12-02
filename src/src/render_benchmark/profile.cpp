#ifdef KEHMRA_PROFILE
#include "kehmra_profile.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#ifdef ARDUINO
#include <Arduino.h>
#include <esp_cpu.h>
#endif

namespace {

struct Measurement {
    uint64_t total = 0, self = 0;
    unsigned calls = 0;
};

std::array<Measurement, KP_count> measurements;
k_profile_scope* active;

uint32_t ticks()
{
#ifdef ARDUINO
    return esp_cpu_get_cycle_count();
#else
    using namespace std::chrono;
    return static_cast<uint32_t>(duration_cast<nanoseconds>(steady_clock::now().time_since_epoch()).count());
#endif
}

} // namespace

void k_profile_begin(k_profile_scope* scope)
{
    scope->parent = active;
    scope->children = 0;
    active = scope;
    scope->start = ticks();
}

void k_profile_end(k_profile_scope* scope, k_profile_id id)
{
    const uint32_t elapsed = ticks() - scope->start;
    auto& m = measurements[id];
    m.total += elapsed;
    m.self += elapsed - scope->children;
    ++m.calls;
    active = scope->parent;
    if (active) active->children += elapsed;
}

namespace render_benchmark {

void reset_profile()
{
    measurements = {};
}

void print_profile(unsigned frames, void (*write)(const char*))
{
    constexpr const char* names[] = {
        "kehmra_execute", "k_draw_text", "k_font_glyph (outline)", "k_quad", "k_cubic", "k_ellipse",
        "k_draw (fill edges)", "k_draw (stroke edges)", "k_scan", "sort edge starts", "video flush", "present"
    };
    static_assert(sizeof(names) / sizeof(*names) == KP_count, "Profiler labels");
#ifdef ARDUINO
    const double ticks_per_ms = getCpuFrequencyMhz() * 1000.0;
#else
    const double ticks_per_ms = 1000000.0;
#endif
    std::array<unsigned, KP_count> rank;
    for (unsigned i = 0; i < rank.size(); ++i) rank[i] = i;
    std::stable_sort(rank.begin(), rank.end(), [](unsigned a, unsigned b) {
        return measurements[a].self > measurements[b].self;
    });
    write("Function                      Calls   Self ms/frame   Total ms/frame\n");
    for (const unsigned id : rank) {
        const auto& m = measurements[id];
        if (!m.calls) continue;
        char line[108];
        std::snprintf(line, sizeof(line), "%-26s %8u %15.4f %16.4f\n",
                      names[id], m.calls, m.self / (ticks_per_ms * frames), m.total / (ticks_per_ms * frames));
        write(line);
    }
}

} // namespace render_benchmark
#endif
