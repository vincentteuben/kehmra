#include "gems.h"

#include <algorithm>
#include <cstring>
#include <vector>

#include "kehmra.h"
#include "scene_output.h"

namespace match3 {
namespace {

struct Point { float x, y; };
struct Gem {
    uint32_t color;
    int vertices;
    Point outline[10];
};

// Original gem cuts. A stone can be identified by silhouette alone.
constexpr Gem gems[] = {
    {0xff536f, 4, {{30,3},{55,30},{30,57},{5,30}}},
    {0x41e7c2, 8, {{21,3},{39,3},{52,16},{52,44},{39,57},{21,57},{8,44},{8,16}}},
    {0xffc763, 6, {{16,7},{44,7},{57,30},{44,53},{16,53},{3,30}}},
    {0x6bb2ff, 5, {{30,4},{56,23},{46,54},{14,54},{4,23}}},
    {0xcc83ff, 10,{{30,3},{37,19},{55,18},{44,32},{49,52},{30,43},{11,52},{16,32},{5,18},{23,19}}},
    {0xc8ee68, 7, {{30,4},{49,12},{57,31},{46,48},{30,56},{14,48},{3,23}}},
};

uint32_t mix(uint32_t a, uint32_t b, unsigned weight)
{
    uint32_t result = 0xff000000u;
    for (unsigned shift : {0u, 8u, 16u}) {
        const unsigned component = ((a >> shift & 255) * (256 - weight)
                                 + (b >> shift & 255) * weight) / 256;
        result |= component << shift;
    }
    return result;
}

Point toward(Point point, Point center, float fraction)
{
    return {point.x + (center.x - point.x) * fraction,
            point.y + (center.y - point.y) * fraction};
}

// Bytecode is built once on boot. The normal VM rasterizes every facet.
struct Art {
    std::vector<uint8_t> bytes;

    void word(uint32_t value)
    {
        for (int i = 0; i < 4; ++i) bytes.push_back(static_cast<uint8_t>(value >> (8 * i)));
    }

    void number(float value)
    {
        uint32_t packed;
        std::memcpy(&packed, &value, sizeof(packed));
        word(packed);
    }

    void polygon(uint32_t color, const Point* points, int count)
    {
        bytes.push_back(K_FILL_COLOR);
        word(color);
        bytes.push_back(K_DRAW_POLYGON);
        word(count);
        for (int i = 0; i < count; ++i) {
            number(points[i].x);
            number(points[i].y);
        }
    }
};

uint32_t* target;
void paint_span(uint16_t x, uint16_t y, uint16_t count, uint32_t color)
{
    auto* row = target + y * gem_side + x;
    const unsigned alpha = color >> 24;
    if (alpha == 255) {
        std::fill_n(row, count, color);
    } else {
        const uint32_t mask = alpha * 0x010101u;
        for (unsigned i = 0; i < count; ++i) {
            const uint32_t destination = row[i];
            row[i] = scene_output::blend_channel(destination >> 24, 255, alpha) << 24 |
                     scene_output::blend_rgb(destination, color, mask);
        }
    }
}

} // namespace

uint32_t gem_color(int gem)
{
    return gems[gem].color;
}

bool raster_gem(int index, uint32_t* pixels)
{
    const Gem& gem = gems[index];
    Point rim[10], table[10];
    for (int i = 0; i < gem.vertices; ++i) {
        rim[i] = toward(gem.outline[i], {30,30}, 0.065f);
        table[i] = toward(gem.outline[i], {29,27}, 0.37f);
    }

    Art art;
    art.bytes.reserve(1000);
    art.bytes.push_back(K_VIEWBOX);
    art.number(0);
    art.number(0);
    art.number(60);
    art.number(60);
    art.polygon(mix(gem.color, 0x091426, 190), gem.outline, gem.vertices);
    for (int i = 0; i < gem.vertices; ++i) {
        const int next = (i + 1) % gem.vertices;
        const float side_light = (rim[i].x + rim[next].x) * 0.25f
                               + (rim[i].y + rim[next].y) * 0.75f;
        const Point facet[] = {rim[i], rim[next], table[next], table[i]};
        const uint32_t color = side_light < 53
            ? mix(gem.color, 0xfffae9, static_cast<unsigned>((53 - side_light) * 4))
            : mix(gem.color, 0x132048, static_cast<unsigned>((side_light - 53) * 3));
        art.polygon(color, facet, 4);
    }
    art.polygon(mix(gem.color, 0xfffaf0, 60), table, gem.vertices);
    for (int i = 0; i < gem.vertices; ++i) {
        const Point a = table[i], b = table[(i + 1) % gem.vertices];
        const Point face[] = {{29,27}, a, b};
        const float altitude = (a.y + b.y) * 0.5f;
        art.polygon(altitude < 27
            ? mix(gem.color, 0xffffff, static_cast<unsigned>(65 + (27 - altitude) * 5))
            : mix(gem.color, 0x33244e, static_cast<unsigned>((altitude - 27) * 5)), face, 3);
    }
    // Two small facets catch a sharp, pale reflected light.
    const Point glint[] = {{23,22},{26,17},{35,16},{29,20}};
    const Point fleck[] = {{20,26},{22,23},{24,24},{22,27}};
    art.polygon(mix(gem.color, 0xfffdf4, 225), glint, 4);
    art.polygon(mix(gem.color, 0xfffdf4, 160), fleck, 4);
    art.bytes.push_back(K_END);

    target = pixels;
    std::fill_n(pixels, gem_side * gem_side, 0);
    const video_t video{gem_side, gem_side, [](uint32_t) {}, nullptr, paint_span, nullptr};
    return kehmra_execute(&video, art.bytes.data(), art.bytes.size()).code == K_OK;
}

} // namespace match3
