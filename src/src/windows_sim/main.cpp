#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <cstdio>
#include <cstdlib>
#include <deque>
#include <map>
#include <memory>

#include "crown_demo.h"
#include "keyboard.h"

namespace {

class SdlSurface : public crown_demo::Surface {
public:
    explicit SdlSurface(SDL_Surface* surface) : surface(surface) {}

    void fillRect(int x, int y, int w, int h, uint32_t color) override
    {
        const SDL_Rect rect{x, y, w, h};
        const uint32_t rgb565 = ((color & 0xf80000u) >> 8)
                              | ((color & 0xfc00u) >> 5) | ((color & 0xf8u) >> 3);
        SDL_FillSurfaceRect(surface, &rect, rgb565);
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
    const SDL_Rect destination{x, y, crown_demo::canvas_side, crown_demo::canvas_side};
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
    const auto px = SDL_clamp(static_cast<int>(x), 0, crown_demo::width - 1);
    const auto py = SDL_clamp(static_cast<int>(y), 0, crown_demo::height - 1);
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
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer("KEHMRA | Tab5 Simulator", crown_demo::width,
                                    crown_demo::height, 0, &window, &renderer)) {
        return error("Create simulator window");
    }
    const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window_owner(window, SDL_DestroyWindow);
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer_owner(renderer, SDL_DestroyRenderer);
    SDL_SetRenderVSync(renderer, 1);
    if (!SDL_SetRenderLogicalPresentation(renderer, crown_demo::width, crown_demo::height,
                                          SDL_LOGICAL_PRESENTATION_LETTERBOX)) {
        return error("Set simulator resolution");
    }
    const auto texture = std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>(
        SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING,
                          crown_demo::height, crown_demo::width), SDL_DestroyTexture);
    const auto screen_owner = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>(
        SDL_CreateSurface(crown_demo::height, crown_demo::width, SDL_PIXELFORMAT_RGB565), SDL_DestroySurface);
    const auto canvas_owner = std::unique_ptr<SDL_Surface, decltype(&SDL_DestroySurface)>(
        SDL_CreateSurface(crown_demo::canvas_side, crown_demo::canvas_side, SDL_PIXELFORMAT_RGB565),
        SDL_DestroySurface);
    if (!texture || !screen_owner || !canvas_owner) return error("Allocate simulator surfaces");
    screen = screen_owner.get();
    canvas = canvas_owner.get();
    if (canvas->pitch != crown_demo::canvas_side * 2) return error("Unexpected canvas pitch");
    SdlSurface display_surface(screen), canvas_surface(canvas);
    const crown_demo::Output output{display_surface, canvas_surface,
        static_cast<uint16_t*>(canvas->pixels), present_canvas, std::malloc};
    if (!crown_demo::start(output)) return error("Initialize crown demo");

    TouchInput inputs;
    std::deque<keyboard_event_t> keys;
    const touch_t touch{crown_demo::width, crown_demo::height, &inputs.queue, read_event<touch_event_t>};
    const keyboard_t keyboard{&keys, read_event<keyboard_event_t>};
    SDL_StartTextInput(window);
    const uint64_t start_us = SDL_GetTicksNS() / 1000;
    // Rotate the shared portrait framebuffer back to landscape around its center.
    const SDL_FRect bounds{(crown_demo::width - crown_demo::height) / 2.0f,
                           (crown_demo::height - crown_demo::width) / 2.0f,
                           float(crown_demo::height), float(crown_demo::width)};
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
        keyboard_event_t key;
        while (keyboard.read_event(keyboard.context, &key)) {
            if (key.type == KEY_DOWN && key.key == SDL_SCANCODE_ESCAPE) running = false;
        }
        if (!running) break;
        const uint64_t frame_us = SDL_GetTicksNS() / 1000;
        crown_demo::render(frame_us - start_us, touch);
        if (!SDL_UpdateTexture(texture.get(), nullptr, screen->pixels, screen->pitch)
            || !SDL_RenderTextureRotated(renderer, texture.get(), nullptr, &bounds, -90.0, nullptr, SDL_FLIP_NONE)
            || !SDL_RenderPresent(renderer)) {
            result = error("Present simulator frame");
            break;
        }
        const uint64_t elapsed = SDL_GetTicksNS() / 1000 - frame_us;
        if (elapsed < 16667) SDL_DelayPrecise((16667 - elapsed) * 1000);
    }
    SDL_StopTextInput(window);
    crown_demo::stop();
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
