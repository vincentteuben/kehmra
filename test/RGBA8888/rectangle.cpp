#include "svg_scene.h"

TEST(RGBA8888, rectangle)
{
    svg_reference(read_svg("RGBA8888/rectangle.svg"), "RGBA8888/rectangle.png");
}
