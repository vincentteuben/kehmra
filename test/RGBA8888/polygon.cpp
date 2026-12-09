#include "svg_scene.h"

TEST(RGBA8888, polygon)
{
    svg_reference(read_svg("RGBA8888/polygon.svg"), "RGBA8888/polygon.png");
}
