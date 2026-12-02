#ifndef KEHMRA_RENDER_BENCHMARK_H
#define KEHMRA_RENDER_BENCHMARK_H

#include "scene_output.h"
#include "touch.h"
#include "video.h"

namespace render_benchmark {

constexpr int width = 1280;
constexpr int height = 720;
constexpr int canvas_width = width;
constexpr int canvas_height = 512;
constexpr int canvas_top = 100;
constexpr int footer_top = canvas_top + canvas_height;
constexpr bool portrait = false;
constexpr const char* title = "KEHMRA | Render Flight";
using scene_output::Output;
using scene_output::Surface;

// A hardware adapter can stage spans before flushing into canvas_pixels.
void set_raster_target(const video_t& video, void (*flush)(), void (*sync_display)() = nullptr);
// For pipelined transfers, record the completed transfer's actual latency.
void record_copy_time(double milliseconds);

#ifdef KEHMRA_TAB5_ATLAS
struct PanelBounds { int x, y, width, height; };
size_t atlas_panel_count();
PanelBounds atlas_panel_bounds(size_t index);
bool bake_atlas_panel(size_t index, const video_t& video);
using AtlasView = bool (*)(float left, float top, float units_per_pixel, int x, int y);
void set_atlas_view(AtlasView draw, Surface& footer);
#endif

bool start(const Output& output);
void render(uint64_t time_us, const touch_t& touch);
void stop();
int read_report(char* buffer, size_t capacity);

#ifdef KEHMRA_PROFILE
bool run_profile(void (*write)(const char*));
void reset_profile();
void print_profile(unsigned frames, void (*write)(const char*));
#endif

} // namespace render_benchmark
#endif
