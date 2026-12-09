#include "svg_scene.h"

TEST(RGBA8888, open_fill)
{
    svg_reference(read_svg("RGBA8888/open_fill.svg"), "RGBA8888/open_fill.png");
}
