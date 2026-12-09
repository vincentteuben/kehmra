#include <gtest/gtest.h>
#include <fstream>
#include <iostream>
#ifdef _WIN32
#include <direct.h>
#else
#include <unistd.h>
#endif

static bool has_references()
{
    return std::ifstream("RGBA8888/acceptance.png", std::ios::binary).good();
}

int main(int argc, char** argv)
{
    if (!has_references()) {
#ifdef _WIN32
        int result = _chdir("test");
#else
        int result = chdir("test");
#endif
        if (result != 0 || !has_references()) {
            std::cerr << "Cannot locate PNG references. Run from repository root.\n";
            return 1;
        }
    }
    ::testing::InitGoogleTest(&argc, argv);
    return RUN_ALL_TESTS();
}
