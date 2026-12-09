#include "svg_scene.h"

TEST(RGBA8888, circle)
{
    svg_reference(read_svg("RGBA8888/circle.svg"), "RGBA8888/circle.png");
}
