#include "field.h"

#include <cmath>

namespace cammo {
namespace {

constexpr uint32_t snow = 0xf8f8f8;
constexpr uint32_t pale_gray = 0xc7c7c7;
constexpr uint32_t gray = 0x7a7a7a;
constexpr uint32_t charcoal = 0x424242;
constexpr int sample_step = 4;
constexpr int sample_side = tile_size / sample_step + 3;
constexpr double horizontal_density = 1.14;
constexpr double vertical_density = 1.38;
static_assert(tile_size % sample_step == 0, "Tiles must share the same world sampling grid");

struct Sample {
    float gray_layer;
    float snow_layer;
    float charcoal_layer;
};

uint64_t mix(uint64_t value)
{
    value = (value ^ (value >> 30)) * 0xbf58476d1ce4e5b9ull;
    value = (value ^ (value >> 27)) * 0x94d049bb133111ebull;
    return value ^ (value >> 31);
}

float blend(float a, float b, float t)
{
    return a + (b - a) * t;
}

Sample blend(const Sample& a, const Sample& b, float t)
{
    return {blend(a.gray_layer, b.gray_layer, t), blend(a.snow_layer, b.snow_layer, t),
            blend(a.charcoal_layer, b.charcoal_layer, t)};
}

float smoothstep(float t)
{
    return t * t * (3.f - 2.f * t);
}

} // namespace

float Field::noise(double x, double y, uint64_t layer) const
{
    const auto ix = static_cast<int64_t>(std::floor(x));
    const auto iy = static_cast<int64_t>(std::floor(y));
    const float u = smoothstep(static_cast<float>(x - ix));
    const float v = smoothstep(static_cast<float>(y - iy));
    const uint64_t salt = mix(seed + layer * 0x9e3779b97f4a7c15ull);
    const uint64_t left = mix(static_cast<uint64_t>(ix) + salt);
    const uint64_t right = mix(static_cast<uint64_t>(ix + 1) + salt);
    const uint64_t top = static_cast<uint64_t>(iy) * 0xd1b54a32d192ed03ull;
    const uint64_t bottom = static_cast<uint64_t>(iy + 1) * 0xd1b54a32d192ed03ull;
    const auto value = [](uint64_t key) { return (mix(key) >> 40) * (2.f / 16777216.f) - 1.f; };
    return blend(blend(value(left + top), value(right + top), u),
                 blend(value(left + bottom), value(right + bottom), u), v);
}

void Field::tile(int64_t column, int64_t row, TilePixels& pixels) const
{
    const double origin_x = static_cast<double>(column) * tile_size;
    const double origin_y = static_cast<double>(row) * tile_size;
    Sample grid[sample_side][sample_side];
    for (int j = 0; j < sample_side; ++j) {
        const double y = (origin_y + (j - 1) * sample_step) * vertical_density;
        for (int i = 0; i < sample_side; ++i) {
            const double x = (origin_x + (i - 1) * sample_step) * horizontal_density;
            const double wx = x + 49.0 * noise(x / 153, y / 123, 1)
                                + 12.0 * noise(x / 65, y / 52, 2);
            const double wy = y + 39.0 * noise(x / 132, y / 109, 3)
                                + 10.0 * noise(x / 57, y / 48, 4);

            // Independent, warped masks overlap like successive layers of paint.
            grid[j][i] = {
                noise(wx / 148, wy / 91, 5) + 0.27f * noise(wx / 64, wy / 44, 6),
                noise((wx + wy * 0.18) / 160, (wy - wx * 0.10) / 112, 7)
                    + 0.34f * noise(wx / 74, wy / 56, 8),
                noise((wx - wy * 0.23) / 141, (wy + wx * 0.08) / 96, 9)
                    + 0.37f * noise(wx / 63, wy / 49, 10)
                    + 0.09f * noise(wx / 35, wy / 27, 11),
            };
        }
    }

    // Sample at texel centers. The gutters are identical to the actual edge
    // texels of adjacent tiles, even when SDL filters across a tile border.
    for (int y = 0; y < texture_size; ++y) {
        const int gy = (y + sample_step - 1) / sample_step;
        const float ty = ((y + sample_step - 1) % sample_step + 0.5f) / sample_step;
        for (int x = 0; x < texture_size; ++x) {
            const int gx = (x + sample_step - 1) / sample_step;
            const float tx = ((x + sample_step - 1) % sample_step + 0.5f) / sample_step;
            const Sample sample = blend(blend(grid[gy][gx], grid[gy][gx + 1], tx),
                                        blend(grid[gy + 1][gx], grid[gy + 1][gx + 1], tx), ty);
            pixels[y * texture_size + x] = sample.charcoal_layer > 0.34f ? charcoal
                                          : sample.snow_layer > 0.25f ? snow
                                          : sample.gray_layer > 0.00f ? gray : pale_gray;
        }
    }
}

} // namespace cammo
