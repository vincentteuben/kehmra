#include "svg_scene.h"
TEST(RGBA8888, direct_cubic)
{
    MemoryDisplay display(64,64,Display::PixelFormat::RGBA8888);
    display.clear(0xFFFFFFFFu);
    Kehmra gfx(display);
    KehmraPaint paint;
    paint.fill=0; paint.stroke=0x000000FFu; paint.stroke_width=3;
    gfx.begin_path(); gfx.move_to(6,49); gfx.cubic_to(14,-42,48,104,58,15); gfx.draw_path(paint);
    EXPECT_EQ(gfx.status(),KehmraStatus::ok);
    EXPECT_FALSE(display.invalid);
    EXPECT_TRUE(compare_png(display,"RGBA8888/direct_cubic.png"));
}
