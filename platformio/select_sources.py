Import("env")
from pathlib import Path

if env["PIOENV"] == "tab5":
    xml = Path(env.subst("$PROJECT_LIBDEPS_DIR")) / env["PIOENV"] / "tinyxml2"
    env.Append(CPPPATH=[str(xml)])

if "test" in env["BUILD_TYPE"]:
    if env["PIOENV"] == "tab5":
        env.Replace(SRC_FILTER=["+<src/kehmra.cpp>", "+<platformio/tinyxml2.cpp>"])
    else:
        env.Replace(SRC_FILTER=["+<src/kehmra.cpp>", "+<test/RGBA8888/*.cpp>", "+<test/svg_edges.cpp>", "+<test/vector_text.cpp>", "+<platformio/stb_png.cpp>", "+<platformio/gtest.cpp>"])
    rasta = Path(env.subst("$PROJECT_LIBDEPS_DIR")) / env["PIOENV"] / "rasta"
    env.Append(CPPPATH=[str(rasta / "include"), str(rasta / "test"), str(rasta / "test" / "vendor")])
    if env["PIOENV"] != "tab5":
        # Older GoogleTest registry manifests do not reliably export both roots.
        gtest = Path(env.subst("$PROJECT_LIBDEPS_DIR")) / env["PIOENV"] / "googletest" / "googletest"
        env.Append(CPPPATH=[str(gtest / "include"), str(gtest)])
        # Library builders may use their own cloned environment; explicit flags
        # propagate the paths to those compilation units too.
        env.Append(CCFLAGS=["-I" + str(gtest / "include"), "-I" + str(gtest)])
