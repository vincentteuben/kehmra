#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <map>
#include <memory>
#include <utility>

#include "camera.h"
#include "field.h"

namespace {

using Tile = std::pair<int64_t, int64_t>;
using Texture = std::unique_ptr<SDL_Texture, decltype(&SDL_DestroyTexture)>;

struct TileBounds {
    int64_t left, top, right, bottom;

    bool contains(const Tile& tile) const
    {
        return tile.first >= left && tile.first <= right && tile.second >= top && tile.second <= bottom;
    }
};

class TileCache {
public:
    TileCache(SDL_Renderer* renderer, uint32_t seed)
        : renderer(renderer), field(seed), pixel_aligned(SDL_strcmp(SDL_GetRendererName(renderer), "software") == 0) {}

    void reset() { textures.clear(); }

    bool draw(const cammo::Camera& camera, int width, int height)
    {
        const double scale = std::max(height / 720.0, width / 1920.0);
        const double left = camera.x - width / (2 * scale);
        const double top = camera.y - height / (2 * scale);
        constexpr int size = cammo::tile_size;
        const TileBounds visible{
            static_cast<int64_t>(std::floor(left / size)),
            static_cast<int64_t>(std::floor(top / size)),
            static_cast<int64_t>(std::ceil((left + width / scale) / size)) - 1,
            static_cast<int64_t>(std::ceil((top + height / scale) / size)) - 1,
        };
        const TileBounds nearby{visible.left - 1, visible.top - 1, visible.right + 1, visible.bottom + 1};
        for (auto tile = textures.begin(); tile != textures.end();) {
            if (nearby.contains(tile->first)) ++tile;
            else tile = textures.erase(tile);
        }

        constexpr SDL_FRect source{1, 1, size, size};
        for (int64_t row = visible.top; row <= visible.bottom; ++row) {
            const float y = screen_edge(row, top, scale);
            const float next_y = screen_edge(row + 1, top, scale);
            for (int64_t col = visible.left; col <= visible.right; ++col) {
                const float x = screen_edge(col, left, scale);
                const float next_x = screen_edge(col + 1, left, scale);
                const SDL_FRect destination{x, y, next_x - x, next_y - y};
                SDL_Texture* texture = get({col, row});
                if (!texture || !SDL_RenderTexture(renderer, texture, &source, &destination)) return false;
            }
        }

        // Fill the ring one tile per frame so entering a new row or column
        // does not generate several textures at once during the animation.
        for (int64_t row = nearby.top; row <= nearby.bottom; ++row) {
            for (int64_t col = nearby.left; col <= nearby.right; ++col) {
                const Tile tile{col, row};
                if (textures.find(tile) == textures.end()) return get(tile) != nullptr;
            }
        }
        return true;
    }

private:
    float screen_edge(int64_t index, double origin, double scale) const
    {
        const double edge = (static_cast<double>(index) * cammo::tile_size - origin) * scale;
        // The software renderer truncates positions and sizes independently.
        // Snap shared edges before subtracting them to avoid one-pixel gaps.
        return pixel_aligned ? std::round(edge) : edge;
    }

    SDL_Texture* get(const Tile& tile)
    {
        const auto found = textures.find(tile);
        if (found != textures.end()) return found->second.get();

        constexpr int size = cammo::texture_size;
        Texture texture(SDL_CreateTexture(renderer, SDL_PIXELFORMAT_XRGB8888,
                                          SDL_TEXTUREACCESS_STATIC, size, size), SDL_DestroyTexture);
        if (!texture) return nullptr;
        field.tile(tile.first, tile.second, pixels);
        if (!SDL_SetTextureScaleMode(texture.get(), SDL_SCALEMODE_LINEAR)
            || !SDL_UpdateTexture(texture.get(), nullptr, pixels.data(), size * sizeof(pixels[0]))) {
            return nullptr;
        }
        return textures.emplace(tile, std::move(texture)).first->second.get();
    }

    SDL_Renderer* renderer;
    cammo::Field field;
    const bool pixel_aligned;
    cammo::TilePixels pixels;
    std::map<Tile, Texture> textures;
};

int error(const char* operation)
{
    std::fprintf(stderr, "%s: %s\n", operation, SDL_GetError());
    return 1;
}

int run()
{
    SDL_Window* window = nullptr;
    SDL_Renderer* renderer = nullptr;
    if (!SDL_CreateWindowAndRenderer("KEHMRA | Snow Cammo", 1280, 720,
                                     SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY,
                                     &window, &renderer)) {
        return error("Create Snow Cammo window");
    }
    const std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window_owner(window, SDL_DestroyWindow);
    const std::unique_ptr<SDL_Renderer, decltype(&SDL_DestroyRenderer)> renderer_owner(renderer, SDL_DestroyRenderer);
    const bool vsync = SDL_SetRenderVSync(renderer, 1);
    std::random_device random;
    TileCache tiles(renderer, random());
    cammo::Camera camera(random());
    uint64_t previous_frame = SDL_GetTicksNS();

    for (;;) {
        const uint64_t frame_start = SDL_GetTicksNS();
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) return 0;
            if (event.type == SDL_EVENT_KEY_DOWN && !event.key.repeat) {
                if (event.key.key == SDLK_ESCAPE) return 0;
                if (event.key.key == SDLK_F11) {
                    SDL_SetWindowFullscreen(window, !(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
                }
            }
            if (event.type == SDL_EVENT_RENDER_DEVICE_RESET) tiles.reset();
        }

        const double elapsed = (frame_start - previous_frame) / 1e9;
        previous_frame = frame_start;
        if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED) {
            SDL_Delay(50);
            continue;
        }
        int width, height;
        if (!SDL_GetCurrentRenderOutputSize(renderer, &width, &height)) return error("Read Snow Cammo viewport");
        if (width <= 0 || height <= 0) {
            SDL_Delay(50);
            continue;
        }

        camera.advance(std::min(elapsed, 0.1));
        if (!tiles.draw(camera, width, height) || !SDL_RenderPresent(renderer)) return error("Draw Snow Cammo frame");

        const uint64_t render_time = SDL_GetTicksNS() - frame_start;
        constexpr uint64_t frame_period = 16666667;
        if (!vsync && render_time < frame_period) SDL_DelayPrecise(frame_period - render_time);
    }
}

} // namespace

int main(int, char**)
{
    if (!SDL_Init(SDL_INIT_VIDEO)) return error("Initialize SDL3");
    const int result = run();
    SDL_Quit();
    return result;
}
