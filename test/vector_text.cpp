#include "svg_scene.h"
TEST(VectorText, DrawsAndMeasures){
    MemoryDisplay display(128,64,Display::PixelFormat::RGBA8888);
    display.clear(0xffffffffu);
    Kehmra gfx(display);
    EXPECT_FLOAT_EQ(Kehmra::text_width("AB\nC",24),48);
    EXPECT_EQ(gfx.text(4,32,"AB",24,0x000000ffu),KehmraStatus::ok);
    EXPECT_FALSE(display.invalid);
    const auto* pixels=static_cast<const uint8_t*>(display.pixels());
    bool ink=false;
    for(size_t i=0;i<128*64*4;i+=4)ink|=pixels[i]!=255;
    EXPECT_TRUE(ink);
    EXPECT_EQ(gfx.text(0,0,"A",0),KehmraStatus::invalid_argument);
}
