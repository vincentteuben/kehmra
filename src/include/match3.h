#ifndef KEHMRA_MATCH3_H
#define KEHMRA_MATCH3_H

#include "scene_output.h"
#include "touch.h"

namespace match3 {

constexpr int width = 720;
constexpr int height = 1280;
constexpr int canvas_side = width;
constexpr bool portrait = true;
constexpr const char* title = "Prism Garden";
using scene_output::Output;
using scene_output::Surface;

bool start(const Output& output);
void render(uint64_t time_us, const touch_t& touch);
void stop();

} // namespace match3
#endif
