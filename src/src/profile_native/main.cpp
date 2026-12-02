#include "render_benchmark.h"

#include <cstdio>
#include <vector>

namespace {
class NullSurface final : public render_benchmark::Surface {
public:
    void fillRect(int, int, int, int, uint32_t) override {}
    uint32_t readPixel(int, int) override { return 0; }
};
}

int main()
{
    using namespace render_benchmark;
    NullSurface surface;
    std::vector<uint16_t> pixels(canvas_width * canvas_height);
    const Output target{surface, surface, pixels.data(), nullptr, nullptr};
    if (!start(target)) return 1;
    const bool success = run_profile([](const char* line) { std::fputs(line, stdout); });
    stop();
    return success ? 0 : 1;
}
