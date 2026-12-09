#include "svg_scene.h"
TEST(SvgEdges, alpha)
{
    MemoryDisplay display(64,64,Display::PixelFormat::RGBA8888);
    Kehmra gfx(display); KehmraPaint paint; paint.fill=0xFF000080;
    display.clear(0xFFFFFFFF); gfx.rect(0,0,16,16,paint);
    EXPECT_EQ(display.get_pixel(4,4),0xFF7F7FFFu);
    display.clear(0); gfx.rect(0,0,16,16,paint);
    EXPECT_EQ(display.get_pixel(4,4),0xFF000080u);
    EXPECT_FALSE(display.invalid);
}
TEST(SvgEdges, arc)
{
    MemoryDisplay display(64,64,Display::PixelFormat::RGBA8888);
    display.clear(0xFFFFFFFF); Kehmra gfx(display);
    const char svg[]="<svg viewBox='0 0 64 64'><g fill='#f00'><path d='M8 32 A24 24 0 0 1 56 32 a24 24 0 0 1 -48 0 Z'/></g></svg>";
    ASSERT_EQ(gfx.render_svg(svg,sizeof(svg)-1),KehmraStatus::ok);
    EXPECT_EQ(display.get_pixel(32,32),0xFF0000FFu);
    EXPECT_EQ(display.get_pixel(7,32),0xFFFFFFFFu);
    EXPECT_FALSE(display.invalid);
}
TEST(SvgEdges, invalid_path)
{
    MemoryDisplay display(64,64,Display::PixelFormat::RGBA8888); Kehmra gfx(display);
    const char svg[]="<svg viewBox='0 0 64 64'><path d='L1 2'/></svg>";
    EXPECT_EQ(gfx.render_svg(svg,sizeof(svg)-1),KehmraStatus::invalid_svg);
}
TEST(SvgEdges, unsupported_text)
{
    MemoryDisplay display(64,64,Display::PixelFormat::RGBA8888); Kehmra gfx(display);
    const char svg[]="<svg viewBox='0 0 64 64'><text>hello</text></svg>";
    EXPECT_EQ(gfx.render_svg(svg,sizeof(svg)-1),KehmraStatus::unsupported);
}

TEST(SvgEdges, inkscape_namedview)
{
    MemoryDisplay display(64,64,Display::PixelFormat::RGBA8888);
    display.clear(0xFFFFFFFF); Kehmra gfx(display);
    const char svg[]="<svg xmlns:sodipodi='http://sodipodi.sourceforge.net/DTD/sodipodi-0.dtd' viewBox='0 0 64 64'><sodipodi:namedview pagecolor='#ffffff'/><rect width='16' height='16' fill='#f00'/></svg>";
    ASSERT_EQ(gfx.render_svg(svg,sizeof(svg)-1),KehmraStatus::ok);
    EXPECT_EQ(display.get_pixel(4,4),0xFF0000FFu);
    EXPECT_EQ(display.get_pixel(32,32),0xFFFFFFFFu);
    EXPECT_FALSE(display.invalid);
}
