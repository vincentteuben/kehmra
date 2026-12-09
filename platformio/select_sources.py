Import("env")
from pathlib import Path

if "test" in env["BUILD_TYPE"]:
    env.Replace(SRC_FILTER=["+<src/kehmra.cpp>", "+<test/RGBA8888/*.cpp>", "+<test/svg_edges.cpp>", "+<platformio/stb_png.cpp>"])
    rasta = Path(env.subst("$PROJECT_LIBDEPS_DIR")) / env["PIOENV"] / "rasta"
    env.Append(CPPPATH=[str(rasta / "include"), str(rasta / "test"), str(rasta / "test" / "vendor")])
