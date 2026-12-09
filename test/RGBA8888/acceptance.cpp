#include "svg_scene.h"

TEST(RGBA8888, acceptance)
{
    auto svg=read_svg("../design/crown.svg");
    ASSERT_FALSE(svg.empty());
    auto start=svg.find("<sodipodi:namedview");
    if(start!=std::string::npos){
        auto end=svg.find("/>",start);
        ASSERT_NE(end,std::string::npos);
        svg.erase(start,end-start+2);
    }
    svg_reference(svg,"RGBA8888/acceptance.png",512,512);
}
