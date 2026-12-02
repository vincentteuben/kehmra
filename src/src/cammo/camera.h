#ifndef KEHMRA_CAMMO_CAMERA_H
#define KEHMRA_CAMMO_CAMERA_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <random>

namespace cammo {

class Camera {
public:
    explicit Camera(uint32_t seed) : random(seed) { next_glide(); }

    void advance(double seconds)
    {
        while (seconds > 0) {
            const double step = std::min(seconds, duration - elapsed);
            const double phase = (elapsed + step * 0.5) / duration;
            // Quintic easing starts and ends each glide with zero acceleration.
            const double blend = phase * phase * phase * (10 + phase * (6 * phase - 15));
            const double heading = start_heading + (end_heading - start_heading) * blend;
            const double speed = 5 * (start_speed + (end_speed - start_speed) * blend);
            x += std::cos(heading) * speed * step;
            y += std::sin(heading) * speed * step;
            seconds -= step;
            elapsed += step;
            if (elapsed >= duration) next_glide();
        }
    }

    double x = 0;
    double y = 0;

private:
    void next_glide()
    {
        elapsed = 0;
        duration = range(4.0, 7.5);
        start_heading = end_heading;
        end_heading += range(-1.35, 1.35);
        start_speed = end_speed;
        end_speed = accelerating ? range(94, 148) : range(16, 38);
        accelerating = !accelerating;
    }

    double range(double low, double high)
    {
        return std::uniform_real_distribution<double>(low, high)(random);
    }

    std::mt19937 random;
    bool accelerating = true;
    double elapsed = 0, duration = 0;
    double start_heading = 0, end_heading = -0.35;
    double start_speed = 0, end_speed = 40;
};

} // namespace cammo
#endif
