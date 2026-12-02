"""Use the 32-bit MinGW SDL3 SDK and place its runtime beside the simulator."""

import os
from pathlib import Path
import shutil

from SCons.Script import COMMAND_LINE_TARGETS

Import("env")

env.Append(CXXFLAGS=["-std=gnu++11"], CFLAGS=["-std=c99"])

if "__test" not in COMMAND_LINE_TARGETS:
    project = Path(env.subst("$PROJECT_DIR"))
    sdk = Path(os.environ.get("SDL3_ROOT", project / ".pio/sdl3-sdk/SDL3-3.4.22"))
    arch = sdk / "i686-w64-mingw32"
    dll = arch / "bin/SDL3.dll"
    import_lib = arch / "lib/libSDL3.dll.a"
    if not dll.is_file() or not import_lib.is_file() or not (arch / "include/SDL3/SDL.h").is_file():
        raise RuntimeError("Set SDL3_ROOT to the extracted SDL3 MinGW SDK (see README.md).")

    env.Append(CPPPATH=[str(arch / "include")], LIBS=[env.File(str(import_lib))])

    build_dir = Path(env.subst("$BUILD_DIR"))
    build_dir.mkdir(parents=True, exist_ok=True)
    destination = build_dir / dll.name
    if not destination.is_file() or destination.read_bytes() != dll.read_bytes():
        shutil.copyfile(dll, destination)
