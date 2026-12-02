#ifndef PRISM_GARDEN_GEMS_H
#define PRISM_GARDEN_GEMS_H

#include <stdint.h>

namespace match3 {

constexpr int gem_side = 75;
constexpr int gem_count = 6;

inline uint16_t rgb565(uint32_t rgb)
{
    return ((rgb & 0xf80000u) >> 8) | ((rgb & 0xfc00u) >> 5) | ((rgb & 0xf8u) >> 3);
}

uint32_t gem_color(int gem);
// The cached image uses premultiplied ARGB8888.
bool raster_gem(int gem, uint32_t* pixels);

} // namespace match3
#endif
