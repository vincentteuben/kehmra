#include "svg_scene.h"
#include <cstring>
#include "../src/vector_font.inc"

namespace {
size_t ink(const MemoryDisplay& d){
    size_t count=0;
    for(int y=0;y<d.get_resolution_y();++y)
        for(int x=0;x<d.get_resolution_x();++x)
            count+=d.get_pixel(x,y)!=0xffffffffu;
    return count;
}
}
TEST(VectorText, MeasuresAndValidates){
    MemoryDisplay d(128,64,Display::PixelFormat::RGBA8888);
    d.clear(0xffffffffu);Kehmra g(d);
    EXPECT_FLOAT_EQ(Kehmra::text_width("AB\nC",24),48);
    EXPECT_FLOAT_EQ(Kehmra::text_width("A B",12),36);
    EXPECT_FLOAT_EQ(Kehmra::text_width("",24),0);
    EXPECT_FLOAT_EQ(Kehmra::text_width(nullptr,24),0);
    EXPECT_FLOAT_EQ(Kehmra::text_width("A",0),0);
    EXPECT_EQ(g.text(0,32,"",24),KehmraStatus::ok);
    EXPECT_EQ(g.text(0,32," ",24),KehmraStatus::ok);
    EXPECT_EQ(ink(d),0u);
    EXPECT_EQ(g.text(0,32,"A",0),KehmraStatus::invalid_argument);
    EXPECT_EQ(g.text(0,32,nullptr,24),KehmraStatus::invalid_argument);
}
TEST(VectorText, AllPrintableASCII){
    MemoryDisplay d(64,64,Display::PixelFormat::RGBA8888);
    Kehmra g(d);
    for(int ch=32;ch<=126;++ch){
        SCOPED_TRACE(ch);
        d.clear(0xffffffffu);
        char s[]={char(ch),0};
        ASSERT_EQ(g.text(4,40,s,32),KehmraStatus::ok);
        if(ch==32)EXPECT_EQ(ink(d),0u);
        else EXPECT_GT(ink(d),0u);
        EXPECT_FALSE(d.invalid);
    }
}
TEST(VectorText, ColorsSizesClippingAndTransparency){
    MemoryDisplay d(128,96,Display::PixelFormat::RGBA8888);
    Kehmra g(d);
    d.clear(0xffffffffu);
    ASSERT_EQ(g.text(4,40,"A",16),KehmraStatus::ok);
    auto small=ink(d);
    d.clear(0xffffffffu);
    ASSERT_EQ(g.text(4,48,"A",48,0xff0000ffu),KehmraStatus::ok);
    EXPECT_GT(ink(d),small);
    bool red=false;
    for(int y=0;y<96;++y)for(int x=0;x<128;++x)red|=d.get_pixel(x,y)==0xff0000ffu;
    EXPECT_TRUE(red);
    d.clear(0xffffffffu);
    ASSERT_EQ(g.text(4,48,"A",48,0x00000000u),KehmraStatus::ok);
    EXPECT_EQ(ink(d),0u);
    ASSERT_EQ(g.text(4,48,"A",48,0x00000080u),KehmraStatus::ok);
    bool half=false;
    for(int y=0;y<96;++y)for(int x=0;x<128;++x)half|=d.get_pixel(x,y)==0x7f7f7fffu;
    EXPECT_TRUE(half);
    ASSERT_EQ(g.text(-8,12,"AB",32),KehmraStatus::ok);
    ASSERT_EQ(g.text(118,100,"AB",32),KehmraStatus::ok);
    EXPECT_FALSE(d.invalid);
}
TEST(VectorText, PixelPerfectAgainstExplicitSVG){
    MemoryDisplay a(256,128,Display::PixelFormat::RGBA8888);
    MemoryDisplay b(256,128,Display::PixelFormat::RGBA8888);
    a.clear(0xffffffffu);b.clear(0xffffffffu);
    Kehmra text(a),svg(b);
    ASSERT_EQ(text.text(8,40,"Ab\n?",32,0x123456ffu),KehmraStatus::ok);
    std::string reference="<svg viewBox='0 0 256 128' fill='#123456'>";
    reference+="<path transform='translate(8 40)' d='"+std::string(k_glyphs['A'-32])+"'/>";
    reference+="<path transform='translate(40 40)' d='"+std::string(k_glyphs['b'-32])+"'/>";
    reference+="<path transform='translate(8 80)' d='"+std::string(k_glyphs['?'-32])+"'/></svg>";
    ASSERT_EQ(svg.render_svg(reference.data(),reference.size()),KehmraStatus::ok);
    EXPECT_EQ(std::memcmp(a.pixels(),b.pixels(),256*128*4),0);
    EXPECT_FALSE(a.invalid);EXPECT_FALSE(b.invalid);
}
TEST(VectorText, UnsupportedByteFallsBack){
    MemoryDisplay a(64,64,Display::PixelFormat::RGBA8888),b(64,64,Display::PixelFormat::RGBA8888);
    a.clear(0xffffffffu);b.clear(0xffffffffu);
    Kehmra x(a),y(b);
    ASSERT_EQ(x.text(4,40,"\x7f",32),KehmraStatus::ok);
    ASSERT_EQ(y.text(4,40,"?",32),KehmraStatus::ok);
    EXPECT_EQ(std::memcmp(a.pixels(),b.pixels(),64*64*4),0);
}
