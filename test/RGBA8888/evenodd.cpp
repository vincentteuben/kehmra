#include "svg_scene.h"

TEST(RGBA8888, evenodd)
{
    svg_reference(read_svg("RGBA8888/evenodd.svg"), "RGBA8888/evenodd.png");
}
