#include "svg_scene.h"

TEST(RGBA8888, line)
{
    svg_reference(read_svg("RGBA8888/line.svg"), "RGBA8888/line.png");
}
