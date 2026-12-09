#include <Arduino.h>
#include <unity.h>
#include "kehmra_performance.h"

void test_RGBA8888_performance()
{
    Serial.println("\nRGBA8888 - 64x64 - calls per ~1 second");
    TEST_ASSERT_TRUE(kehmra_benchmark::run([](const char* name, uint64_t count) {
        Serial.printf("%-24s%12llu%s\n", name, static_cast<unsigned long long>(count), "x");
        delay(10);
    }));
}

void test_vector_text()
{
    MemoryDisplay display(64,64,Display::PixelFormat::RGBA8888);
    Kehmra gfx(display);
    TEST_ASSERT_EQUAL_FLOAT(48,Kehmra::text_width("AB",24));
    for(int ch=32;ch<=126;++ch){
        char value[]={char(ch),0};
        display.clear(0xffffffffu);
        TEST_ASSERT_EQUAL(int(KehmraStatus::ok),int(gfx.text(4,40,value,32)));
        bool ink=false;
        for(int y=0;y<64;++y)for(int x=0;x<64;++x)
            ink|=display.get_pixel(x,y)!=0xffffffffu;
        TEST_ASSERT_EQUAL(ch!=32,ink);
        TEST_ASSERT_FALSE(display.invalid);
    }
}

void setup()
{
    Serial.begin(115200);
    delay(3000);
    UNITY_BEGIN();
    RUN_TEST(test_vector_text);
    RUN_TEST(test_RGBA8888_performance);
    UNITY_END();
}

void loop() { delay(1000); }
