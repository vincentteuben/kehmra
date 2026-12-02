#ifndef KEHMRA_CROWN_SCENE_H
#define KEHMRA_CROWN_SCENE_H

#include "scene_output.h"
#include "touch.h"

namespace crown_scene {

constexpr int width = 1280;
constexpr int height = 720;
constexpr int canvas_width = height;
constexpr int canvas_height = height;
constexpr bool portrait = false;
constexpr const char* title = "KEHMRA | Crown";
using scene_output::Output;
using scene_output::Surface;

bool start(const Output& output);
bool render(uint64_t time_us, const touch_t& touch);
void stop();

} // namespace crown_scene
#endif
