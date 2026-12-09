#include "svg_scene.h"

TEST(RGBA8888, ellipse)
{
    svg_reference(read_svg("RGBA8888/ellipse.svg"), "RGBA8888/ellipse.png");
}
