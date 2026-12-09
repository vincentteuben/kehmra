enable_language(C)
find_package(GTest QUIET)
if(NOT GTest_FOUND)
    set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
    set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
    FetchContent_Declare(googletest GIT_REPOSITORY https://github.com/google/googletest.git GIT_TAG v1.15.2)
    FetchContent_MakeAvailable(googletest)
endif()
add_executable(test_kehmra
    "${RASTA_SOURCE_DIR}/test/vendor/stb_png.c"
    svg_edges.cpp vector_text.cpp
    RGBA8888/circle.cpp
    RGBA8888/closed_stroke.cpp
    RGBA8888/concave.cpp
    RGBA8888/cubic.cpp
    RGBA8888/ellipse.cpp
    RGBA8888/evenodd.cpp
    RGBA8888/filled_path.cpp
    RGBA8888/line.cpp
    RGBA8888/line_diagonal.cpp
    RGBA8888/nonzero.cpp
    RGBA8888/nonzero_hole.cpp
    RGBA8888/open_fill.cpp
    RGBA8888/polygon.cpp
    RGBA8888/polyline.cpp
    RGBA8888/quadratic.cpp
    RGBA8888/rectangle.cpp
    RGBA8888/direct_cubic.cpp
    RGBA8888/acceptance.cpp
    RGBA8888/logo.cpp
    RGBA8888/performance.cpp
)
target_include_directories(test_kehmra PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} "${RASTA_SOURCE_DIR}/test" "${RASTA_SOURCE_DIR}/test/vendor")
target_compile_features(test_kehmra PRIVATE cxx_std_17)
target_link_libraries(test_kehmra PRIVATE kehmra GTest::gtest_main)
include(GoogleTest)
gtest_discover_tests(test_kehmra WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
