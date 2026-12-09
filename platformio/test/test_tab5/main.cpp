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

void setup()
{
    Serial.begin(115200);
    delay(3000);
    UNITY_BEGIN();
    RUN_TEST(test_RGBA8888_performance);
    UNITY_END();
}

void loop() { delay(1000); }
