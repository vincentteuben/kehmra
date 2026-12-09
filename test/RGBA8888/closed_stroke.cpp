#include "svg_scene.h"

TEST(RGBA8888, closed_stroke)
{
    svg_reference(read_svg("RGBA8888/closed_stroke.svg"), "RGBA8888/closed_stroke.png");
}
