#pragma once
#include <gtest/gtest.h>
#include "kehmra.h"
#include "memory_display.h"
#include "compare_png.h"
#include <fstream>
#include <cstdlib>
#include <iterator>
#include <string>
inline std::string read_svg(const char* path) {
    std::ifstream in(path,std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(in),{});
}
inline void compare_reference(const MemoryDisplay& display,const char* reference,int w,int h) {
    int rw=0,rh=0,channels=0;
    auto* expected=stbi_load(reference,&rw,&rh,&channels,4);
    ASSERT_NE(expected,nullptr);
    if(rw!=w||rh!=h){stbi_image_free(expected);FAIL()<<"Reference dimensions differ";return;}
    const auto* actual=static_cast<const uint8_t*>(display.pixels());
    size_t different=0, total=size_t(w)*h;
    unsigned max_delta=0;
    for(size_t i=0;i<total;++i){
        unsigned delta=0;
        for(unsigned c=0;c<4;++c){
            int d=int(actual[i*4+c])-int(expected[i*4+c]);
            unsigned a=unsigned(d<0?-d:d);
            if(a>delta)delta=a;
        }
        if(delta){if(std::getenv("KEHMRA_REGENERATE"))std::cout<<"PIXEL_PATCH "<<reference<<" "<<i<<" "<<unsigned(actual[i*4])<<" "<<unsigned(actual[i*4+1])<<" "<<unsigned(actual[i*4+2])<<" "<<unsigned(actual[i*4+3])<<std::endl;if(different<5)std::cout<<"DIFF "<<reference<<" ("<<i%w<<","<<i/w<<") delta="<<delta<<std::endl;++different;}
        if(delta>max_delta)max_delta=delta;
    }
    stbi_image_free(expected);
    std::cout<<"DIFF SUMMARY "<<reference<<" "<<different<<"/"<<total<<" max_channel_delta="<<max_delta<<std::endl;
    EXPECT_EQ(different,size_t(0));
}

inline void svg_reference(const std::string& svg,const char* reference,int w=64,int h=64) {
    ASSERT_FALSE(svg.empty());
    MemoryDisplay display(w,h,Display::PixelFormat::RGBA8888);
    display.clear(0xFFFFFFFFu);
    Kehmra gfx(display);
    ASSERT_EQ(gfx.render_svg(svg.data(),svg.size()),KehmraStatus::ok);
    EXPECT_FALSE(display.invalid);
    compare_reference(display,reference,w,h);
}
