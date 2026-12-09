#include "svg_scene.h"

TEST(RGBA8888, cubic)
{
    svg_reference(read_svg("RGBA8888/cubic.svg"), "RGBA8888/cubic.png");
}
