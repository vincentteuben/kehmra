#ifndef KEHMRA_TEXT_EDITOR_H
#define KEHMRA_TEXT_EDITOR_H

#include "keyboard.h"
#include "scene_output.h"
#include "touch.h"

namespace text_editor {

constexpr int width = 1024;
constexpr int height = 640;
constexpr int canvas_width = width;
constexpr int canvas_height = height;
constexpr bool portrait = false;
constexpr const char* title = "KEHMRA | Text Editor";
using scene_output::Output;
using scene_output::Surface;

bool start(const Output& output);
bool render(uint64_t time_us, const touch_t& touch, const keyboard_t& keyboard);
void stop();

} // namespace text_editor
#endif
