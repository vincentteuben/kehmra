#ifndef KEHMRA_CROWN_DEMO_H
#define KEHMRA_CROWN_DEMO_H

#include "scene_output.h"
#include "touch.h"

namespace crown_demo {

constexpr int width = 1280;
constexpr int height = 720;
constexpr int canvas_side = 480;
constexpr bool portrait = false;
constexpr const char* title = "KEHMRA | Tab5 Simulator";
using scene_output::Output;
using scene_output::Surface;

bool start(const Output& output);
void render(uint64_t time_us, const touch_t& touch);
void stop();
unsigned pulse_count();

} // namespace crown_demo
#endif
