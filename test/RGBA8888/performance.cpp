#include "kehmra_performance.h"
#include <gtest/gtest.h>
#include <iomanip>
#include <iostream>

TEST(RGBA8888, performance)
{
    std::cout << "\nRGBA8888 - 64x64 - calls per ~1 second\n";
    EXPECT_TRUE(kehmra_benchmark::run([](const char* name, uint64_t count) {
        std::cout << std::left << std::setw(24) << name
                  << std::right << std::setw(12) << count << "x" << std::endl;
    }));
}
