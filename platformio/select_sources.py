Import("env")
from pathlib import Path

if "test" in env["BUILD_TYPE"]:
    if env["PIOENV"] == "tab5":
        env.Replace(SRC_FILTER=["+<src/kehmra.cpp>"])
    else:
        env.Replace(SRC_FILTER=["+<src/kehmra.cpp>", "+<test/RGBA8888/*.cpp>", "+<test/svg_edges.cpp>", "+<platformio/stb_png.cpp>", "+<platformio/gtest.cpp>"])
    rasta = Path(env.subst("$PROJECT_LIBDEPS_DIR")) / env["PIOENV"] / "rasta"
    env.Append(CPPPATH=[str(rasta / "include"), str(rasta / "test"), str(rasta / "test" / "vendor")])
    if env["PIOENV"] != "tab5":
        # Older GoogleTest registry manifests do not reliably export both roots.
        gtest = Path(env.subst("$PROJECT_LIBDEPS_DIR")) / env["PIOENV"] / "googletest" / "googletest"
        env.Append(CPPPATH=[str(gtest / "include"), str(gtest)])
        # Library builders may use their own cloned environment; explicit flags
        # propagate the paths to those compilation units too.
        env.Append(CCFLAGS=["-I" + str(gtest / "include"), "-I" + str(gtest)])
