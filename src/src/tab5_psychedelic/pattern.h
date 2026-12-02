#pragma once

#include <cmath>
#include <cstdint>

namespace psychedelic {

// Coordinates are in the Tab5 panel's native orientation.
constexpr int width = 720;
constexpr int height = 1280;
constexpr int quarter_width = width / 4;
constexpr int quarter_height = height / 4;
constexpr int angles = 64;

struct Color { int r, g, b; };
constexpr Color palettes[][6] = {
    {{11, 5, 65}, {38, 53, 239}, {35, 229, 244}, {183, 255, 207}, {255, 44, 170}, {126, 28, 246}},
    {{53, 9, 47}, {219, 35, 82}, {255, 142, 49}, {255, 240, 122}, {220, 92, 250}, {92, 23, 154}},
    {{6, 43, 61}, {18, 123, 194}, {23, 233, 170}, {234, 255, 115}, {96, 123, 255}, {171, 53, 208}},
    {{26, 9, 56}, {105, 46, 218}, {245, 51, 166}, {255, 190, 133}, {81, 227, 255}, {33, 75, 181}},
};

inline Color mix(Color a, Color b, int weight)
{
    return {a.r + (b.r - a.r) * weight / 256, a.g + (b.g - a.g) * weight / 256,
            a.b + (b.b - a.b) * weight / 256};
}

class Pattern {
public:
    void start()
    {
        constexpr float tau = 6.283185307f;
        for (int i = 0; i < 256; ++i) sine_[i] = int(std::sin(i * tau / 256) * 127);
        for (int y = 0; y < quarter_height; ++y) {
            for (int x = 0; x < quarter_width; ++x) {
                const float dx = quarter_width - x - .5f, dy = quarter_height - y - .5f;
                const int radius = int(std::sqrt(dx*dx + dy*dy) * .685f);
                const int angle = int(std::atan2(dy, dx) * (angles - 1) * 4 / tau + .5f);
                coordinates_[y][x] = uint16_t(radius * angles + angle);
            }
        }
    }

    void frame(uint32_t time_ms)
    {
        constexpr unsigned palette_ms = 4800;
        constexpr unsigned palette_count = sizeof(palettes) / sizeof(*palettes);
        const unsigned p = time_ms / palette_ms % palette_count;
        const int fade = int(time_ms % palette_ms * 256 / palette_ms);
        const int eased = fade * fade * (768 - 2*fade) / 65536;
        for (int i = 0; i < 256; ++i) {
            const int section = i * 6;
            const unsigned j = section >> 8, k = (j + 1) % 6;
            const auto color = mix(mix(palettes[p][j], palettes[p][k], section & 255),
                                   mix(palettes[(p + 1) % palette_count][j],
                                       palettes[(p + 1) % palette_count][k], section & 255), eased);
            for (int light = 0; light < 16; ++light) {
                const int level = 39 + 14*light;
                const int r = color.r * level >> 11, g = color.g * level >> 10, b = color.b * level >> 11;
                shades_[light][i] = uint16_t(r << 11 | g << 5 | b);
            }
        }

        const int drift = time_ms / 13, turn = time_ms / 20, wave = time_ms / 7;
        const int morph = 128 + sin_at(time_ms / 19);
        const int petals = 90 + sin_at(time_ms / 34) / 3;
        for (int r = 0; r < 256; ++r) {
            const int curl = sin_at(r * 2 - turn) / 2;
            const int pulse = sin_at(r * 5 - wave);
            const int bloom = r < 48 ? r : 48;
            for (int a = 0; a < angles; ++a) {
                const int theta = a + curl;
                const int lobes = (sin_at(theta * 8 + turn) * (256 - morph) +
                                   sin_at(theta * 12 - turn) * morph) >> 8;
                const int ribbon = r * 5 + (lobes * petals >> 7) + pulse / 3 - wave;
                const int arch = sin_at(theta * 4 - drift + r * 3);
                const int facet = sin_at(ribbon);
                const int contour = 127 - (facet < 0 ? -facet : facet);
                const int light = 3 + (contour >> 4) + ((arch + 128) >> 6) + (bloom >> 5);
                const int hue = r * 3 + theta * 3 + lobes / 2 + drift + arch / 3;
                colors_[r * angles + a] = shades_[light][hue & 255];
            }
        }
    }

    void row(uint32_t* pixels, int y) const
    {
        const int half_y = y / 2;
        const int quarter_y = half_y < quarter_height ? half_y : height / 2 - 1 - half_y;
        const auto* coordinates = coordinates_[quarter_y];
        for (int x = 0; x < quarter_width; ++x) {
            const uint32_t color = colors_[coordinates[x]];
            const uint32_t doubled = color | color << 16;
            pixels[x] = doubled;
            pixels[width / 2 - 1 - x] = doubled;
        }
    }

private:
    int sin_at(int phase) const { return sine_[unsigned(phase) & 255]; }

    int8_t sine_[256];
    uint16_t coordinates_[quarter_height][quarter_width];
    uint16_t colors_[256 * angles];
    uint16_t shades_[16][256];
};

} // namespace psychedelic
