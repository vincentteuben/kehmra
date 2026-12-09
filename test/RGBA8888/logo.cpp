#include "svg_scene.h"
TEST(RGBA8888, logo)
{
    svg_reference(read_svg("../design/khemra_black.svg"),"RGBA8888/logo.png",4096,4096);
}
