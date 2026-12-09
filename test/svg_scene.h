#pragma once
#include <gtest/gtest.h>
#include "kehmra.h"
#include "memory_display.h"
#include "compare_png.h"
#include <fstream>
#include <iterator>
#include <string>
inline std::string read_svg(const char* path) {
    std::ifstream in(path,std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in),{});
}
inline void svg_reference(const std::string& svg,const char* reference,int w=64,int h=64) {
    ASSERT_FALSE(svg.empty());
    MemoryDisplay display(w,h,Display::PixelFormat::RGBA8888);
    display.clear(0xFFFFFFFFu);
    Kehmra gfx(display);
    ASSERT_EQ(gfx.render_svg(svg.data(),svg.size()),KehmraStatus::ok);
    EXPECT_FALSE(display.invalid);
    EXPECT_TRUE(compare_png(display,reference));
}
