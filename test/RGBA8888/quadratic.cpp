#include "svg_scene.h"

TEST(RGBA8888, quadratic)
{
    svg_reference(read_svg("RGBA8888/quadratic.svg"), "RGBA8888/quadratic.png");
}
