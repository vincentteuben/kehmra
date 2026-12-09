#include "svg_scene.h"

TEST(RGBA8888, filled_path)
{
    svg_reference(read_svg("RGBA8888/filled_path.svg"), "RGBA8888/filled_path.png");
}
