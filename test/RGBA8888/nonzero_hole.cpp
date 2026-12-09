#include "svg_scene.h"

TEST(RGBA8888, nonzero_hole)
{
    svg_reference(read_svg("RGBA8888/nonzero_hole.svg"), "RGBA8888/nonzero_hole.png");
}
