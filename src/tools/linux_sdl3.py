"""Link a native Linux simulator against the installed SDL3 development files."""

import os
from pathlib import Path
import subprocess

from SCons.Script import COMMAND_LINE_TARGETS

Import("env")


def pkg_config_path():
    paths = []
    root = os.environ.get("SDL3_ROOT")
    if root:
        prefix = Path(root)
        paths.extend(
            str(path)
            for path in (
                prefix / "lib/pkgconfig",
                prefix / "lib64/pkgconfig",
                prefix / "share/pkgconfig",
            )
            if path.is_dir()
        )
    configured = os.environ.get("PKG_CONFIG_PATH")
    if configured:
        paths.append(configured)
    return os.pathsep.join(paths)


def sdl3_flags(option):
    process_env = os.environ.copy()
    search_path = pkg_config_path()
    if search_path:
        process_env["PKG_CONFIG_PATH"] = search_path
    try:
        return subprocess.check_output(
            ["pkg-config", option, "sdl3"],
            env=process_env,
            stderr=subprocess.STDOUT,
            text=True,
        ).strip()
    except FileNotFoundError as exc:
        raise RuntimeError(
            "pkg-config is required to build the Linux SDL3 simulators."
        ) from exc
    except subprocess.CalledProcessError as exc:
        detail = exc.output.strip()
        raise RuntimeError(
            "SDL3 development files were not found. Install SDL3 and make "
            "sdl3.pc visible through pkg-config (or set SDL3_ROOT to its prefix)."
            + (f"\n{detail}" if detail else "")
        ) from exc


if "__test" not in COMMAND_LINE_TARGETS:
    env.MergeFlags(sdl3_flags("--cflags"))
    env.MergeFlags(sdl3_flags("--libs"))
env.AppendUnique(CXXFLAGS=["-std=gnu++11"], CFLAGS=["-std=c99"])
