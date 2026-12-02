#ifndef KEHMRA_WEIGHT_DEMO_H
#define KEHMRA_WEIGHT_DEMO_H

#include "scene_output.h"
#include "touch.h"

namespace weight_demo {

constexpr int width = 720;
constexpr int height = 1280;
constexpr int canvas_side = 8;
constexpr bool portrait = true;
constexpr const char* title = "KEHMRA | Weight";
using scene_output::Output;
using scene_output::Surface;

bool start(const Output& output);
void render(uint64_t time_us, const touch_t& touch);
void stop();

} // namespace weight_demo
#endif
