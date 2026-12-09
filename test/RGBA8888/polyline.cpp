#include "svg_scene.h"

TEST(RGBA8888, polyline)
{
    svg_reference(read_svg("RGBA8888/polyline.svg"), "RGBA8888/polyline.png");
}
