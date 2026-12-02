#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cstdio>
#include <cstdlib>
#include <deque>
#include <map>
#include <memory>

#ifdef KEHMRA_RENDER_BENCHMARK
#include "render_benchmark.h"
namespace scene = render_benchmark;
#elif defined(KEHMRA_MATCH3)
#include "match3.h"
namespace scene = match3;
#elif defined(KEHMRA_WEIGHT_DEMO)
#include "weight_demo.h"
namespace scene = weight_demo;
#elif defined(KEHMRA_TYPE_DEMO)
#include "type_demo.h"
namespace scene = type_demo;
#elif defined(KEHMRA_TEXT_EDITOR)
#include "text_editor.h"
namespace scene = text_editor;
#elif defined(KEHMRA_SIMPLE_CROWN)
#include "crown_scene.h"
namespace scene = crown_scene;
#else
#include "crown_demo.h"
namespace scene = crown_demo;
#endif
#include "keyboard.h"

namespace {

#if defined(KEHMRA_RENDER_BENCHMARK) || defined(KEHMRA_TEXT_EDITOR) || defined(KEHMRA_SIMPLE_CROWN)
constexpr int canvas_width = scene::canvas_width, canvas_height = scene::canvas_height;
constexpr bool direct_pixels = true;
#else
constexpr int canvas_width = scene::canvas_side, canvas_height = scene::canvas_side;
constexpr bool direct_pixels = scene::portrait;
#endif

class SdlSurface : public scene::Surface {
public:
    explicit SdlSurface(SDL_Surface* surface) : surface(surface) {}

    void fillRect(int x, int y, int w, int h, uint32_t color) override
    {
        const SDL_Rect rect{x, y, w, h};
        const uint32_t rgb565 = ((color & 0xf80000u) >> 8)
                              | ((color & 0xfc00u) >> 5) | ((color & 0xf8u) >> 3);
        SDL_FillSurfaceRect(surface, &rect, rgb565);
    }

    uint32_t readPixel(int x, int y) override
    {
        const auto* row = reinterpret_cast<const uint16_t*>(
            static_cast<const uint8_t*>(surface->pixels) + y * surface->pitch);
        return scene_output::rgb888(row[x]);
    }

private:
    SDL_Surface* surface;
};

struct TouchInput {
    std::deque<touch_event_t> queue;
    std::map<SDL_FingerID, touch_event_t> fingers;
    touch_event_t mouse{TOUCH_UP, 0, 0, 0};
    bool mouse_down = false;
};

SDL_Surface* screen;
SDL_Surface* canvas;

void present_canvas(int x, int y)
{
    const SDL_Rect destination{x, y, canvas_width, canvas_height};
    SDL_BlitSurface(canvas, nullptr, screen, &destination);
}

template <typename Event>
bool read_event(void* context, Event* event)
{
    auto& queue = *static_cast<std::deque<Event>*>(context);
    if (queue.empty()) return false;
    *event = queue.front();
    queue.pop_front();
    return true;
}

touch_event_t touch_point(touch_event_type type, uint8_t id, float x, float y)
{
    const auto px = SDL_clamp(static_cast<int>(x), 0, scene::width - 1);
    const auto py = SDL_clamp(static_cast<int>(y), 0, scene::height - 1);
    return {type, id, static_cast<uint16_t>(px), static_cast<uint16_t>(py)};
}

void handle_touch(const SDL_Event& event, TouchInput& input)
{
    switch (event.type) {
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (event.button.button != SDL_BUTTON_LEFT || event.button.which == SDL_TOUCH_MOUSEID) break;
        input.mouse_down = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
        input.mouse = touch_point(input.mouse_down ? TOUCH_DOWN : TOUCH_UP, 0,
                                  event.button.x, event.button.y);
        input.queue.push_back(input.mouse);
        break;
    case SDL_EVENT_MOUSE_MOTION:
        if (input.mouse_down && event.motion.which != SDL_TOUCH_MOUSEID) {
            input.mouse = touch_point(TOUCH_MOVE, 0, event.motion.x, event.motion.y);
            input.queue.push_back(input.mouse);
        }
        break;
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_CANCELED: {
        if (event.tfinger.touchID == SDL_MOUSE_TOUCHID) break;
        const auto key = event.tfinger.fingerID;
        auto finger = input.fingers.find(key);
        if (event.type == SDL_EVENT_FINGER_DOWN && finger == input.fingers.end()) {
            uint8_t id = 1;
            while (id < 16) {
                bool used = false;
                for (const auto& entry : input.fingers) used = used || entry.second.id == id;
                if (!used) break;
                ++id;
            }
            if (id == 16) break;
            finger = input.fingers.emplace(key, touch_point(TOUCH_DOWN, id,
                       event.tfinger.x, event.tfinger.y)).first;
        }
        if (finger == input.fingers.end()) break;
        const bool released = event.type == SDL_EVENT_FINGER_UP || event.type == SDL_EVENT_FINGER_CANCELED;
        if (released) {
            // Some devices provide no coordinates on release.
            finger->second.type = event.type == SDL_EVENT_FINGER_UP ? TOUCH_UP : TOUCH_CANCEL;
        } else {
            finger->second = touch_point(event.type == SDL_EVENT_FINGER_DOWN ? TOUCH_DOWN : TOUCH_MOVE,
                                         finger->second.id, event.tfinger.x, event.tfinger.y);
        }
        input.queue.push_back(finger->second);
        if (released) input.fingers.erase(finger);
        break;
    }
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        if (input.mouse_down) {
            input.mouse.type = TOUCH_CANCEL;
            input.queue.push_back(input.mouse);
            input.mouse_down = false;
        }
        for (auto& finger : input.fingers) {
            finger.second.type = TOUCH_CANCEL;
            input.queue.push_back(finger.second);
        }
        input.fingers.clear();
        break;
    default: break;
    }
}

void handle_keyboard(const SDL_Event& event, std::deque<keyboard_event_t>& keyboard)
{
    if (event.type == SDL_EVENT_KEY_DOWN || event.type == SDL_EVENT_KEY_UP) {
        const SDL_Keymod mod = event.key.mod;
        const auto modifiers = static_cast<uint16_t>(
            (mod & SDL_KMOD_SHIFT ? KEY_MOD_SHIFT : 0) | (mod & SDL_KMOD_CTRL ? KEY_MOD_CTRL : 0)
            | (mod & SDL_KMOD_ALT ? KEY_MOD_ALT : 0) | (mod & SDL_KMOD_GUI ? KEY_MOD_GUI : 0));
        keyboard.push_back({event.type == SDL_EVENT_KEY_DOWN ? KEY_DOWN : KEY_UP,
                            static_cast<uint16_t>(event.key.scancode), modifiers, event.key.repeat, 0});
    } else if (event.type == SDL_EVENT_TEXT_INPUT) {
        const char* text = event.text.text;
        while (*text) {
            keyboard.push_back({KEY_TEXT, 0, 0, false, SDL_StepUTF8(&text, nullptr)});
        }
    }
}

int error(const char* operation)
{
    std::fprintf(stderr, "%s: %s\n", operation, SDL_GetError());
    return 1;
}

int run()
{
    int window_height = scene::height;
    SDL_Rect usable;
    if (scene::portrait && SDL_GetDisplayUsableBounds(SDL_GetPrimaryDisplay(), &usable)) {
        window_height = SDL_min(window_height, SDL_max(240, usable.h - 56));
    }
    const int window_width = window_height * scene::width / scene::height;
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer(scene::title, window_width,
                                    window_height, 0, &window, &renderer)) {
        return error("Create simulator window");
    }
    const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window_owner(window, SDL_DestroyWindow);
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer_owner(renderer, SDL_DestroyRenderer);
#ifdef KEHMRA_RENDER_BENCHMARK
    SDL_SetRenderVSync(renderer, 0);
#else
    SDL_SetRenderVSync(renderer, 1);
#endif
    if (!SDL_SetRenderLogicalPresentation(renderer, scene::width, scene::height,
                                          SDL_LOGICAL_PRESENTATION_LETTERBOX)) {
        return error("Set simulator resolution");
    }
    const int pixel_width = direct_pixels ? scene::width : scene::height;
    const int pixel_height = direct_pixels ? scene::height : scene::width;
    const auto texture = std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>(
        SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING,
                          pixel_width, pixel_height), SDL_DestroyTexture);
    const auto screen_owner = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>(
        SDL_CreateSurface(pixel_width, pixel_height, SDL_PIXELFORMAT_RGB565), SDL_DestroySurface);
    const auto canvas_owner = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>(
        SDL_CreateSurface(canvas_width, canvas_height, SDL_PIXELFORMAT_RGB565),
        SDL_DestroySurface);
    if (!texture || !screen_owner || !canvas_owner) return error("Allocate simulator surfaces");
    screen = screen_owner.get();
    canvas = canvas_owner.get();
    if (canvas->pitch != canvas_width * 2) return error("Unexpected canvas pitch");
    SdlSurface display_surface(screen), canvas_surface(canvas);
    const scene::Output output{display_surface, canvas_surface,
        static_cast<uint16_t*>(canvas->pixels), present_canvas, std::malloc};
    if (!scene::start(output)) return error("Initialize scene");

    TouchInput inputs;
    std::deque<keyboard_event_t> keys;
    const touch_t touch{scene::width, scene::height, &inputs.queue, read_event<touch_event_t>};
    const keyboard_t keyboard{&keys, read_event<keyboard_event_t>};
#ifdef KEHMRA_TEXT_EDITOR
    if (!SDL_StartTextInput(window)) {
        scene::stop();
        return error("Start keyboard text input");
    }
#else
    SDL_StartTextInput(window);
#endif
    const uint64_t start_us = SDL_GetTicksNS() / 1000;
    // Rotate the shared portrait framebuffer back to landscape around its center.
    const SDL_FRect bounds{(scene::width - scene::height) / 2.0f,
                           (scene::height - scene::width) / 2.0f,
                           float(scene::height), float(scene::width)};
    bool running = true;
    int result = 0;
    while (running) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT) running = false;
            SDL_ConvertEventToRenderCoordinates(renderer, &event);
            handle_touch(event, inputs);
            handle_keyboard(event, keys);
        }
#ifndef KEHMRA_TEXT_EDITOR
        keyboard_event_t key;
        while (keyboard.read_event(keyboard.context, &key)) {
            if (key.type == KEY_DOWN && key.key == KEY_SCAN_ESCAPE) running = false;
        }
#endif
        if (!running) break;
        const uint64_t frame_us = SDL_GetTicksNS() / 1000;
#ifdef KEHMRA_TEXT_EDITOR
        if (!scene::render(frame_us - start_us, touch, keyboard)) break;
#elif defined(KEHMRA_SIMPLE_CROWN)
        if (!scene::render(frame_us - start_us, touch)) {
            result = 1;
            break;
        }
#else
        scene::render(frame_us - start_us, touch);
#endif
        const bool uploaded = SDL_UpdateTexture(texture.get(), nullptr, screen->pixels, screen->pitch);
        const bool drawn = uploaded && (direct_pixels
            ? SDL_RenderTexture(renderer, texture.get(), nullptr, nullptr)
            : SDL_RenderTextureRotated(renderer, texture.get(), nullptr, &bounds, -90.0, nullptr, SDL_FLIP_NONE));
        if (!drawn || !SDL_RenderPresent(renderer)) {
            result = error("Present simulator frame");
            break;
        }
#ifdef KEHMRA_RENDER_BENCHMARK
        char report[160];
        if (scene::read_report(report, sizeof(report)) > 0) {
            std::fputs(report, stdout);
            std::fflush(stdout);
        }
#else
        const uint64_t elapsed = SDL_GetTicksNS() / 1000 - frame_us;
        if (elapsed < 16667) SDL_DelayPrecise((16667 - elapsed) * 1000);
#endif
    }
    SDL_StopTextInput(window);
    scene::stop();
    return result;
}

} // namespace

int main(int, char**)
{
    if (!SDL_Init(SDL_INIT_VIDEO)) return error("Initialize SDL3");
    const int result = run();
    SDL_Quit();
    return result;
}
