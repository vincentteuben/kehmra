#include "svg_scene.h"

TEST(RGBA8888, line_diagonal)
{
    svg_reference(read_svg("RGBA8888/line_diagonal.svg"), "RGBA8888/line_diagonal.png");
}
