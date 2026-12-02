#include "render_benchmark.h"
#include "kehmra.h"
#include "kehmra_profile.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <vector>

namespace render_benchmark {
namespace {

struct Panel {
    float x, y, width, height;
    const uint8_t* bytes;
    size_t size;
};
#include "benchmark_scene.h"

struct Camera { float x, y, span; };
constexpr Camera stops[] = {
    {545, 300, 500}, {1212, 340, 480}, {1968, 278, 556},
    {2010, 996, 410}, {1195, 959, 529}, {520, 1008, 460}
};
constexpr size_t stop_count = sizeof(stops) / sizeof(stops[0]);
constexpr uint64_t leg_us = 3200000;
constexpr int stats_y = 631;
constexpr uint32_t hud_background = 0x121c32;
constexpr uint32_t ink = 0xffe6eeff;
constexpr uint32_t muted = 0xff99aacb;
constexpr uint32_t accent = 0xff86e7d2;
using Clock = std::chrono::steady_clock;

struct Measurements {
    double vm = 0, copy = 0, peak = 0;
    unsigned frames = 0;
};
const Output* output;
const video_t* raster_target;
void (*flush_raster)();
void (*sync_display)();
std::vector<uint8_t> program;
Measurements sample;
double copy_time;
uint64_t sample_start;
bool failed, report_pending;
char last_report[160];
Surface* text_surface;
#ifdef KEHMRA_TAB5_ATLAS
AtlasView atlas_view;
Surface* stats_surface;
bool stats_background_ready;
#endif

Camera camera_at(uint64_t time_us)
{
    const uint64_t loop_time = time_us % (leg_us * stop_count);
    const size_t leg = loop_time / leg_us;
    const float t = float(loop_time % leg_us) / leg_us;
    // Ninth-order easing puts most of the travel in the middle and brings
    // the camera smoothly to rest at both ends. Mirror the first half for
    // numerical stability as the camera approaches the next stop.
    const float u = std::min(t, 1.f - t);
    const float u2 = u * u;
    const float half = u2 * u2 * u * (126 + u * (-420 + u * (540 + u * (-315 + u * 70))));
    const float progress = t <= .5f ? half : 1.f - half;
    const float sweep = 4.f * progress * (1.f - progress);
    const Camera a = stops[leg], b = stops[(leg + 1) % stop_count];
    const float dx = b.x - a.x, dy = b.y - a.y;
    const float banking = .065f * sweep;
    return {
        a.x + dx * progress - dy * banking,
        a.y + dy * progress + dx * banking,
        a.span + (b.span - a.span) * progress + 130.f * sweep
    };
}

uint16_t rgb565(uint32_t rgb)
{
    return ((rgb & 0xf80000u) >> 8) | ((rgb & 0xfc00u) >> 5) | ((rgb & 0xf8u) >> 3);
}

void clear(uint32_t color)
{
    std::fill_n(output->canvas_pixels, canvas_width * canvas_height, rgb565(color));
}

void span(uint16_t x, uint16_t y, uint16_t count, uint32_t color)
{
    std::fill_n(output->canvas_pixels + y * canvas_width + x, count, rgb565(color));
}

void rectangle(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint32_t color)
{
    const uint16_t pixel = rgb565(color);
    uint16_t* row = output->canvas_pixels + y * canvas_width + x;
    for (unsigned line = 0; line < h; ++line, row += canvas_width) {
        std::fill_n(row, w, pixel);
    }
}

void hud_span(uint16_t x, uint16_t y, uint16_t count, uint32_t color)
{
    text_surface->drawFastHLine(x, y, count, color & 0x00ffffffu);
}

const video_t viewport{canvas_width, canvas_height, clear, nullptr, span, rectangle};
const video_t hud{width, height, nullptr, nullptr, hud_span, nullptr};

void text(Surface& surface, int x, int baseline, int size, uint32_t color, const char* value)
{
    text_surface = &surface;
    kehmra_draw_string(&hud, x, baseline, size, color, value);
}

void word(size_t offset, float number)
{
    uint32_t packed;
    std::memcpy(&packed, &number, sizeof(packed));
    for (unsigned i = 0; i < 4; ++i) {
        program[offset + i] = static_cast<uint8_t>(packed >> (8 * i));
    }
}

void viewbox(float left, float top, float w, float h)
{
    program.assign(std::begin(benchmark_prefix), std::end(benchmark_prefix));
    // ViewBox follows the five-byte Clear command.
    word(6, left);
    word(10, top);
    word(14, w);
    word(18, h);
}

unsigned submit(Camera camera, bool write_program = true)
{
    camera.span = std::max(320.0f, camera.span);
    const float w = camera.span * canvas_width / canvas_height;
    const float left = camera.x - w / 2, top = camera.y - camera.span / 2;
    if (write_program) viewbox(left, top, w, camera.span);
    unsigned visible = 0;
    for (const auto& panel : benchmark_panels) {
        if (panel.x >= left + w || panel.x + panel.width <= left ||
            panel.y >= top + camera.span || panel.y + panel.height <= top) continue;
        if (write_program) program.insert(program.end(), panel.bytes, panel.bytes + panel.size);
        ++visible;
    }
    if (write_program) program.push_back(K_END);
    return visible;
}

void draw_stats(double fps, double vm, double copy, unsigned panels, float zoom)
{
    if (sync_display) sync_display();
#ifdef KEHMRA_TAB5_ATLAS
    auto& screen = stats_surface ? *stats_surface : output->display;
    const bool redraw_all = !stats_surface || !stats_background_ready;
    stats_background_ready = stats_surface != nullptr;
#else
    auto& screen = output->display;
    const bool redraw_all = true;
#endif
    screen.startWrite();
    if (redraw_all) {
        screen.fillRect(0, footer_top, width, height - footer_top, hud_background);
        screen.drawFastHLine(0, footer_top, width, 0x394765);
    } else {
        // The labels and dividers stay in the offscreen buffer.
        screen.fillRect(26, stats_y + 23, 860, 48, hud_background);
        screen.fillRect(928, stats_y + 6, width - 928, 38, hud_background);
    }
    struct Metric { const char* label; double value; const char* format; uint32_t color; };
    const Metric metrics[] = {
        {"FRAMES / SEC", fps, "%.1f", 0xff86e7d2},
#ifdef KEHMRA_TAB5_ATLAS
        {atlas_view ? "ATLAS FRAME" : "KEHMRA", vm, "%.2f ms", 0xffb7adff},
        {atlas_view ? "DMA WAIT" : "FRAME COPY", copy, "%.2f ms", 0xffffb685},
#else
        {"KEHMRA", vm, "%.2f ms", 0xffb7adff},
        {"FRAME COPY", copy, "%.2f ms", 0xffffb685},
#endif
    };
    char value[48];
    for (int i = 0; i < 3; ++i) {
        const int x = 26 + i * 292;
        if (redraw_all) text(screen, x, stats_y + 17, 26, muted, metrics[i].label);
        std::snprintf(value, sizeof(value), metrics[i].format, metrics[i].value);
        text(screen, x, stats_y + 61, 48, metrics[i].color, value);
    }
    if (redraw_all) screen.drawFastVLine(901, stats_y + 2, 68, 0x394765);
    std::snprintf(value, sizeof(value), "Zoom %.2fx  /  %u panels", zoom, panels);
    text(screen, 928, stats_y + 34, 33, ink, value);
#ifdef KEHMRA_TAB5_ATLAS
    if (redraw_all) text(screen, 928, stats_y + 63, 24, muted,
                         atlas_view ? "1280 x 512  /  vector atlas" : "1280 x 512  /  live vector");
#else
    text(screen, 928, stats_y + 63, 24, muted, "1280 x 512  /  no frame cache");
#endif
    screen.endWrite();
}

double ms(Clock::duration duration)
{
    return std::chrono::duration<double, std::milli>(duration).count();
}

} // namespace

void set_raster_target(const video_t& video, void (*flush)(), void (*sync)())
{
    raster_target = &video;
    flush_raster = flush;
    sync_display = sync;
}

void record_copy_time(double milliseconds)
{
    copy_time = milliseconds;
}

#ifdef KEHMRA_TAB5_ATLAS
size_t atlas_panel_count()
{
    return sizeof(benchmark_panels) / sizeof(*benchmark_panels);
}

PanelBounds atlas_panel_bounds(size_t index)
{
    const auto& panel = benchmark_panels[index];
    return {int(panel.x), int(panel.y), int(panel.width), int(panel.height)};
}

bool bake_atlas_panel(size_t index, const video_t& video)
{
    const auto& panel = benchmark_panels[index];
    viewbox(panel.x, panel.y, panel.width, panel.height);
    program.insert(program.end(), panel.bytes, panel.bytes + panel.size);
    program.push_back(K_END);
    return kehmra_execute(&video, program.data(), program.size()).code == K_OK;
}

void set_atlas_view(AtlasView draw, Surface& footer)
{
    atlas_view = draw;
    stats_surface = &footer;
    stats_background_ready = false;
    draw_stats(0, 0, 0, 0, 1);
}
#endif

bool start(const Output& target)
{
    if (!target.canvas_pixels) return false;
    output = &target;
    failed = report_pending = false;
    sample = {};
    sample_start = 0;
    size_t capacity = sizeof(benchmark_prefix) + 1;
    for (const auto& panel : benchmark_panels) capacity += panel.size;
    program.reserve(capacity);
    auto& screen = output->display;
    screen.startWrite();
    screen.fillRect(0, 0, width, height, 0x0d1528);
    screen.fillRect(0, 0, width, canvas_top - 1, hud_background);
    screen.drawFastHLine(0, canvas_top - 1, width, 0x394765);
    text(screen, 24, 72, 81, ink, "Render Flight");
    text(screen, 812, 47, 31, accent, "KEHMRA / LIVE BENCHMARK");
    text(screen, 812, 76, 26, muted, "Vector text and logos");
    screen.endWrite();
    draw_stats(0, 0, 0, 0, 1);
    return true;
}

void render(uint64_t time_us, const touch_t& touch)
{
    touch_event_t ignored;
    while (touch.read_event(touch.context, &ignored)) {}
    if (failed) return;
    const Camera camera = camera_at(time_us);
#ifdef KEHMRA_TAB5_ATLAS
    const bool use_atlas = atlas_view != nullptr;
#else
    const bool use_atlas = false;
#endif
    const unsigned panels = submit(camera, !use_atlas);
    const auto t0 = Clock::now();
    bool cached = false;
    copy_time = -1;
#ifdef KEHMRA_TAB5_ATLAS
    if (atlas_view) {
        const float span = std::max(320.0f, camera.span);
        const float units = span / canvas_height;
        cached = atlas_view(camera.x - units * canvas_width / 2, camera.y - span / 2, units, 0, canvas_top);
        if (!cached) {
            atlas_view = nullptr;
            stats_surface = nullptr;
            submit(camera);
        }
    }
#endif
    if (!cached) {
        const auto status = kehmra_execute(raster_target ? raster_target : &viewport,
                                           program.data(), program.size());
        if (status.code != K_OK) {
            failed = report_pending = true;
            std::snprintf(last_report, sizeof(last_report), "KEHMRA: %s at byte %zu\n",
                          kehmra_error(status.code), status.offset);
            return;
        }
        if (flush_raster) flush_raster();
    }
    const auto t1 = Clock::now();
    if (!cached) output->present_canvas(0, canvas_top);
    const auto t2 = Clock::now();

    const double vm = ms(t1 - t0);
    sample.vm += vm;
    sample.copy += copy_time >= 0 ? copy_time : ms(t2 - t1);
    sample.peak = std::max(sample.peak, vm);
    ++sample.frames;
    if (time_us - sample_start < 1000000) return;

    const double fps = sample.frames * 1000000.0 / (time_us - sample_start);
    const double average_vm = sample.vm / sample.frames;
    const double average_copy = sample.copy / sample.frames;
    const float zoom = canvas_height / camera.span;
    draw_stats(fps, average_vm, average_copy, panels, zoom);
    std::snprintf(last_report, sizeof(last_report),
                  "Render Flight: %.1f FPS | %s %.2f ms (peak %.2f) | %s %.2f ms | %.2fx | %u panels\n",
                  fps, cached ? "atlas" : "VM", average_vm, sample.peak,
                  cached ? "DMA wait" : "copy", average_copy, zoom, panels);
    report_pending = true;
    sample = {};
    sample_start = time_us;
}

int read_report(char* buffer, size_t capacity)
{
    if (!report_pending) return 0;
    report_pending = false;
    return std::snprintf(buffer, capacity, "%s", last_report);
}

#ifdef KEHMRA_PROFILE
bool run_profile(void (*write)(const char*))
{
    const auto& video = raster_target ? *raster_target : viewport;
    constexpr unsigned frames = 48;
    char line[96];
    for (bool coverage : {false, true}) {
        write(coverage ? "PROFILE Opcode stress (48 frames)\n" : "PROFILE Render Flight (48 frames)\n");
        if (sync_display) sync_display();
        reset_profile();
        const auto begin = Clock::now();
        for (unsigned i = 0; i < frames; ++i) {
            if (coverage) {
                program.assign(std::begin(benchmark_stress), std::end(benchmark_stress));
                word(6, float(int(i % 9) - 4) * .75f);
            } else {
                submit(camera_at(i * (leg_us * stop_count / frames)));
            }
            const auto status = kehmra_execute(&video, program.data(), program.size());
            if (status.code != K_OK) {
                std::snprintf(line, sizeof(line), "PROFILE error at byte %zu: %s\n",
                              status.offset, kehmra_error(status.code));
                write(line);
                return false;
            }
            if (flush_raster) flush_raster();
            if (output->present_canvas) {
                KP_BEGIN(present);
                output->present_canvas(0, canvas_top);
                KP_END(present);
            }
        }
        if (sync_display) sync_display();
        const double elapsed = ms(Clock::now() - begin);
        std::snprintf(line, sizeof(line), "Wall %.2f ms/frame | %.2f FPS\n", elapsed / frames, frames * 1000 / elapsed);
        write(line);
        print_profile(frames, write);
    }
    write("PROFILE done\n");
    return true;
}
#endif

void stop()
{
    program.clear();
    output = nullptr;
#ifdef KEHMRA_TAB5_ATLAS
    atlas_view = nullptr;
    stats_surface = nullptr;
#endif
}

} // namespace render_benchmark
