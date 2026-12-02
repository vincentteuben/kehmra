#ifndef KEHMRA_CAMMO_FIELD_H
#define KEHMRA_CAMMO_FIELD_H

#include <array>
#include <cstdint>

namespace cammo {

constexpr int tile_size = 256;
constexpr int texture_size = tile_size + 2; // One neighboring texel on each edge.
using TilePixels = std::array<uint32_t, texture_size * texture_size>;

class Field {
public:
    explicit Field(uint32_t seed) : seed(seed) {}
    void tile(int64_t column, int64_t row, TilePixels& pixels) const;

private:
    float noise(double x, double y, uint64_t layer) const;
    uint64_t seed;
};

} // namespace cammo
#endif
