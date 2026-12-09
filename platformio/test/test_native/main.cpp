#include <gtest/gtest.h>
#include <filesystem>
#include <iostream>

int main(int argc, char** argv)
{
    namespace fs = std::filesystem;
    if (!fs::exists("RGBA8888/acceptance.png")) {
        std::error_code error;
        fs::current_path("test", error);
        if (error || !fs::exists("RGBA8888/acceptance.png")) {
            std::cerr << "Cannot locate PNG references. Run from repository root.\n";
            return 1;
        }
    }
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
