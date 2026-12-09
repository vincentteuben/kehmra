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



#include "../../src/vector_font.inc"
#include <cstring>

TEST(RGBA8888, acceptance_crown_and_vector_text)
{
    auto source=read_svg("../design/crown.svg");
    ASSERT_FALSE(source.empty());
    auto start=source.find("<sodipodi:namedview");
    if(start!=std::string::npos){
        auto end=source.find("/>",start);
        ASSERT_NE(end,std::string::npos);
        source.erase(start,end-start+2);
    }
    // Render the original 512x512 crown independently. Preserve its pixels
    // and append a separate 80-pixel caption region.
    MemoryDisplay crown(512,512,Display::PixelFormat::RGBA8888);
    crown.clear(0xffffffffu);
    Kehmra original(crown);
    ASSERT_EQ(original.render_svg(source.data(),source.size()),KehmraStatus::ok);
    compare_reference(crown,"RGBA8888/acceptance.png",512,512);
    MemoryDisplay actual(512,592,Display::PixelFormat::RGBA8888);
    MemoryDisplay expected(512,592,Display::PixelFormat::RGBA8888);
    actual.clear(0xffffffffu);expected.clear(0xffffffffu);
    for(int y=0;y<512;++y)for(int x=0;x<512;++x){
        actual.set_pixel(x,y,crown.get_pixel(x,y));
        expected.set_pixel(x,y,crown.get_pixel(x,y));
    }
    Kehmra text(actual),reference(expected);
    const char* title="KEHMRA";
    const float left=(512-Kehmra::text_width(title,32))/2;
    ASSERT_EQ(text.text(left,560,title,32),KehmraStatus::ok);
    std::string svg="<svg viewBox='0 0 512 592'>";
    for(int i=0;title[i];++i){
        svg+="<path transform='translate("+std::to_string(int(left)+32*i)+" 560)' d='"+
            std::string(k_glyphs[title[i]-32])+"'/>";
    }
    svg+="</svg>";
    ASSERT_EQ(reference.render_svg(svg.data(),svg.size()),KehmraStatus::ok);
    EXPECT_EQ(std::memcmp(actual.pixels(),expected.pixels(),512*592*4),0);
    EXPECT_EQ(std::memcmp(actual.pixels(),crown.pixels(),512*512*4),0);
    EXPECT_FALSE(actual.invalid);EXPECT_FALSE(expected.invalid);
}
