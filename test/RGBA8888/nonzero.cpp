#include "svg_scene.h"

TEST(RGBA8888, nonzero)
{
    svg_reference(read_svg("RGBA8888/nonzero.svg"), "RGBA8888/nonzero.png");
}
