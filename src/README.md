# KEHMRA · 2D Graphics Virtual Machine

**Version 0.1.0 — native development baseline**

[![Tests](https://github.com/vincentteuben/kehmra/actions/workflows/tests.yml/badge.svg)](https://github.com/vincentteuben/kehmra/actions/workflows/tests.yml)

A portable, C99, single-header 2D vector graphics VM. SVG is one input language, not the runtime's architecture. Bytecode is the functional interface; pixel-exact PPMs are the visual regression contract.

![Original KEHMRA logo rendered by the VM](assets/kehmra_preview.png)

## Quick start (PlatformIO / VS Code)

1. Open the repository's `src` folder containing `platformio.ini` as the PlatformIO project. The repository's `design` folder contains the original SVG designs.
2. Install PlatformIO IDE and have a native GCC-compatible toolchain on PATH. On Windows, use an MSYS2 UCRT64 or MinGW-w64 GCC toolchain (make its `bin` directory available to VS Code). On Ubuntu, install `build-essential` and Python 3.
3. Run **PlatformIO: Test** for the `native` environment, or use its terminal:

```sh
pio test -e native
pio run -e native
```

PlatformIO will need to fetch its Native platform and Unity the first time, unless they are already cached. The C engine and the native demo have no third-party runtime dependencies. The archive intentionally does not vendor PlatformIO or Unity. PlatformIO execution and Windows execution have not been verified in the creation environment; the same C sources were compiled and tested using GCC and Clang on Linux.

## Quick start without PlatformIO

Python 3 and a C99 compiler are enough. Run these commands from the repository's `src` folder (the PlatformIO project root):

```sh
python tools/run_tests.py
python tools/run_tests.py --cc clang
```

On systems where Python is named `python3`, substitute `python3`. The runner builds both the CLI and the exact same C test file used by PlatformIO (with a tiny standalone assertion adapter instead of Unity), runs the C suite, and checks the SVG compiler end to end. Add `--sanitize` on a compiler with ASan/UBSan support, or `--skip-loader` to run only the C tests.

## Render the original logo

The binary is already included; to compile the original SVG yourself:

```sh
python tools/svg_loader.py assets/khemra_black.svg build/logo.bin
```

Create `build/` first if you have not run the standalone test runner. Render using the CLI built by that runner:

```sh
# Linux
./build/kehmra build/logo.bin build/logo.ppm 4096 4096
# Windows PowerShell
.\build\kehmra.exe build/logo.bin build/logo.ppm 4096 4096
```

The CLI accepts `input.bin output.ppm width height`. With the PlatformIO build, invoke the corresponding executable in `.pio/build/native/` instead. A 1280×720 render uses the same bytecode; the viewBox is centered with preserved aspect ratio. PPM is written as binary P6 RGB888; the 4096² image is about 48 MiB before compression.

## Runtime integration

Put `include/kehmra.h` and `include/video.h` in your include path. In **exactly one** C translation unit:

```c
#define KEHMRA_IMPLEMENTATION
#include "kehmra.h"
```

All other files simply include `kehmra.h`. Implement the video callbacks; the VM does not own a framebuffer, hardware driver, SVG parser or operating system integration.

```c
static const uint8_t example[] = {
    0x00, 0xff, 0xff, 0xff, 0xff, // Clear(white)
    0x03,                       // DrawRectangle(8, 8, 16, 16)
    0x00, 0x00, 0x00, 0x41,
    0x00, 0x00, 0x00, 0x41,
    0x00, 0x00, 0x80, 0x41,
    0x00, 0x00, 0x80, 0x41,
    0xff                        // End
};
// video_t video = { width, height, clear, set_pixel, fill_span, fill_rect };
// kehmra_status result = kehmra_execute(&video, example, sizeof example);
```

## Project layout

```text
kehmra/
├── platformio.ini
├── README.md
├── KEHMRA.md                  architecture and design choices
├── include/
│   ├── video.h                hardware-independent video contract
│   ├── kehmra.h               VM + GfxLib, single-header runtime
│   └── kehmra_host.h          native framebuffer / PPM adapter
├── src/main.c                 native rendering CLI
├── assets/
│   ├── khemra_black.svg       original source, unmodified
│   └── kehmra_preview.png     downscaled preview from the actual render
├── test/
│   ├── test_vm/test_vm.c      Unity / standalone black-box C tests
│   ├── fixtures/              raw binary streams and independent SVG inputs
│   └── reference/             committed P6 goldens, independent logo oracle
├── tools/
│   ├── svg_loader.py          offline SVG → bytecode compiler
│   ├── create_fixtures.py     independent bytecode fixture builder
│   ├── run_tests.py           native build + VM/loader tests
│   └── check_svg_oracle.py     optional Cairo-based independent review
└── docs/                      bytecode, test policy, verification evidence
```

## Scope

All 23 defined v0.1 opcodes are implemented. The current SVG subset covers seven shapes (line, rect, circle, ellipse, polyline, polygon, path), compound paths and both fill rules; the loader normalizes M/L/H/V/C/S/Q/T/A/Z, relative and absolute forms. It is not a full SVG 2 renderer. No gradients, text, animations, arbitrary transforms, antialiasing, clipping paths, masks, CSS, or configurable stroke caps/joins yet. The runtime has round strokes, framebuffer clipping, solid ARGB paint and centered uniform viewBox mapping. The offline loader rejects many unsupported visual features instead of silently approximating them.

See [architecture](KEHMRA.md), [bytecode ABI](docs/bytecode.md), [tests](docs/testing.md), and [verification](docs/verification.md).
