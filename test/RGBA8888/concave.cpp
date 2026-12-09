#include "svg_scene.h"

TEST(RGBA8888, concave)
{
    svg_reference(read_svg("RGBA8888/concave.svg"), "RGBA8888/concave.png");
}
