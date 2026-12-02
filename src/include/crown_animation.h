#ifndef KEHMRA_CROWN_ANIMATION_H
#define KEHMRA_CROWN_ANIMATION_H

#include <cmath>

namespace crown_animation {

constexpr float turn = 6.283185307f;
constexpr float radians_per_second = 0.41f;

// Nearby points follow the same traveling waves. Integer harmonics keep
// the motion continuous when the base phase wraps.
inline void deform(float (&point)[2], float phase)
{
    const float x = point[0];
    const float y = point[1];
    point[0] += 1.65f * std::sin(0.048f * y - 3.0f * phase)
              + 0.75f * std::sin(0.060f * x + 0.033f * y + 5.0f * phase);
    point[1] += 1.35f * std::sin(0.050f * x + 2.0f * phase)
              + 0.65f * std::sin(0.045f * y - 0.025f * x - 7.0f * phase);
}

} // namespace crown_animation
#endif
