# KEHMRA · 2D Graphics Virtual Machine

**Bytecode ABI v1.0**

[![Tests](https://github.com/vincentteuben/kehmra/actions/workflows/tests.yml/badge.svg)](https://github.com/vincentteuben/kehmra/actions/workflows/tests.yml)

A portable C99 2D vector graphics VM. The implementation uses one header and a generated font table. SVG is one input language. Bytecode is the functional interface, and pixel-exact PPMs are the visual regression contract.

![Original KEHMRA logo rendered by the VM](assets/kehmra_preview.png)

## Quick start (PlatformIO / VS Code)

1. Open the repository's `src` folder containing `platformio.ini` as the PlatformIO project. The repository's `design` folder contains the original SVG designs.
2. Install PlatformIO IDE and the [SDL3 development files](#desktop-simulators-windows-and-linux) for your desktop. On Windows, PlatformIO installs MinGW/GCC automatically. On Linux, use a GCC-compatible system toolchain.
3. Use **Project Tasks → General → Build** for your environment or build and start the crown animation from a terminal.

```powershell
pio run -e windows_x86
.\.pio\build\windows_x86\program.exe
```

```sh
pio run -e linux
./.pio/build/linux/program
```

Both targets display the crown on white and animate its points with traveling waves. Press Escape to close the window. `windows_x86` is the project default. Run `pio test -e windows_x86` on Windows or `pio test -e linux` on Linux for the Unity tests. The standalone rendering CLI uses `windows_cli` on Windows and `native` on Linux/macOS.

## Quick start without PlatformIO

Python 3 and a C99 compiler are enough. Run these commands from the repository's `src` folder (the PlatformIO project root):

```sh
python tools/run_tests.py
python tools/run_tests.py --cc clang
```

On systems where Python is named `python3`, substitute `python3`. The runner builds both the CLI and the exact same C test file used by PlatformIO (with a tiny standalone assertion adapter instead of Unity), runs the C suite, and checks the SVG compiler end to end. Add `--sanitize` on a compiler with ASan/UBSan support, or `--skip-loader` to run only the C tests.

## Render the crown at 1280×720

From this `src` project folder:

```sh
python tools/render_crown.py --open
```

The helper builds the CLI with PlatformIO (`windows_cli` on Windows, `native` elsewhere). If PlatformIO is missing or its build fails, it tries GCC on PATH. Use `--cc gcc` or `--cc "C:\path\to\gcc.exe"` to choose an installed compiler directly. It compiles `../design/crown.svg` and writes `build/crown.bin`, `build/crown.ppm`, and `build/crown.png`. `--open` opens the PNG on Windows. PNG export uses Python's standard library.

To render the checked-in crown bytecode directly after `pio run -e windows_cli`:

```powershell
New-Item -ItemType Directory -Force build | Out-Null
.\.pio\build\windows_cli\program.exe assets\crown.bin build\crown.ppm 1280 720
```

The committed `assets/crown.bin` corresponds to the original SVG; the loader tests check that it stays in sync. The crown's translation and uniform rotation/scale matrices are flattened into coordinates by the offline compiler. Paths and circles support `translate(...)` and similarity `matrix(...)` transforms; non-uniform scale, skew, other transform functions, and transforms on other shapes remain unsupported.

## M5Stack Tab5 firmware

The `TAB5` environment (also available as `tab5`) embeds `assets/crown.bin` in the firmware and renders it
with KEHMRA on the full 1280×720 landscape display. Smooth traveling waves
deform the crown's path points, Bézier control points, and circle centers.
The crown stays centered on white. USB serial at 115200 baud reports FPS
and average draw and display times about once a second. If the USB host
stops reading, a full transmit buffer drops reports while animation continues.

Use pioarduino Core 6.2.0 for the pinned ESP32-P4 platform.

```sh
pio run -e TAB5
pio run -e TAB5 -t upload
```

The build produces `.pio/build/TAB5/firmware.bin`. Connect the Tab5 over USB
for upload.

For the full-screen color demo, use `pio run -e tab5_demo -t upload`. It
precomputes animated crown poses with KEHMRA at startup, then cycles the
colors, orbiting light trails, and side ribbons in real time. The demo logs
its measured frame rate over USB serial at 115200 baud.

### Desktop simulators (Windows and Linux)

Extract the [SDL3 MinGW development SDK](https://github.com/libsdl-org/SDL/releases/tag/release-3.4.22)
and point `SDL3_ROOT` to the extracted folder containing `i686-w64-mingw32`.
The simulator target copies `SDL3.dll` next to the executable at build time.

```powershell
$env:SDL3_ROOT = 'C:\path\to\SDL3-3.4.22'
pio run -e windows_sim
.\.pio\build\windows_sim\program.exe
```

On Linux, install the SDL3 development files so `pkg-config --cflags --libs sdl3`
succeeds, then use the corresponding `linux_*` target. If SDL3 is installed in
a private prefix, set `SDL3_ROOT` to that prefix or add its pkg-config directory
to `PKG_CONFIG_PATH`.

```sh
pio run -e linux_sim
./.pio/build/linux_sim/program
```

`windows_sim` and `linux_sim` present the colorful `tab5_demo` at 1280×720. Left-click anywhere
to launch an energy pulse. Nearby crown points move as the wave reaches them.
Press Escape to close the simulator. The Tab5 touchscreen triggers the same
effect with a tap.

### Snow Cammo

`linux_cammo` generates an endless snow-camouflage field of overlapping spots
in four shades of gray. The camera glides across the field, gradually changing
direction and speed. Press F11 to toggle fullscreen or Escape to exit.

```sh
pio run -e linux_cammo
./.pio/build/linux_cammo/program
```

### Prism Garden

Prism Garden is an original portrait match-three game with six faceted gems
rasterized by KEHMRA. Drag a gem to its neighbor or select two neighboring
gems. Rows and columns of three or more shatter, then new gems fall into
place. A swap without a match flips back.

```powershell
pio run -e windows_match3
.\.pio\build\windows_match3\program.exe
```

On Linux, replace `windows_match3` with `linux_match3` and run
`./.pio/build/linux_match3/program`. The Windows build uses the same SDL3 SDK
as the simulator. For the Tab5,
build with `pio run -e tab5_match3` or add `-t upload` to flash the game.

### Type in Color

The portrait font demo includes an animated color gradient, a pangram, and
all 96 slots from `design/kehmra-font.svg`. Build it with
`pio run -e windows_type` and run `.pio\build\windows_type\program.exe`,
or use `linux_type` and `./.pio/build/linux_type/program` on Linux. Build the
Tab5 firmware with `pio run -e tab5_type`.

Call `kehmra_draw_string(&video, x, baseline_y, size, argb, text)` for direct
rendering in device pixels. Bytecode programs use `DrawString` (`0x35`).
The built-in font covers ASCII 0x20 through 0x7F and uses `?` for unsupported
characters. Run `python tools/extract_font.py` from the PlatformIO project root
to regenerate the font table after editing the atlas.

### Text editor

Build and run the Windows editor with the SDL3 SDK used by the simulator.

```powershell
pio run -e windows_editor
.\.pio\build\windows_editor\program.exe
```

On Linux, build `linux_editor` and run `./.pio/build/linux_editor/program`.

The editor opens with an empty document. Place the caret with a mouse click
or touchscreen tap. Select text by dragging with the mouse or a finger,
by holding Shift with the arrow keys, Home, or End, or by pressing Ctrl+A.
Typing replaces the selection, and Backspace or Delete removes it.
Enter inserts a line break, Tab inserts four spaces, and Esc closes the
window. The view scrolls to keep the caret visible. KEHMRA's bundled font
shows unsupported characters as `?`.

The Windows editor uses `kehmra_draw_string_lcd`. It samples glyphs at
subpixel resolution and delivers filtered coverage for horizontal RGB
stripes. The editor blends each channel into the current background,
including the selection highlight.
Glyph advances preserve the original side bearings from the SVG atlas.
`kehmra_glyph_advance` gives the same pair spacing used by the renderer,
so caret positioning and hit testing follow the text.

### Render Flight

The landscape demo flies across six colorful panels of vector text and
logos in a 1280×512 viewport. `tab5_render_benchmark` rasterizes the panels
with KEHMRA at startup, then pans and zooms a compressed atlas at the
display refresh rate. Windows renders the original bytecode every frame.

```powershell
pio run -e windows_render_benchmark
.\.pio\build\windows_render_benchmark\program.exe
pio run -e tab5_render_benchmark -t upload
```

On Linux, use `linux_render_benchmark` and run
`./.pio/build/linux_render_benchmark/program`. The weight demo follows the
same naming scheme: `windows_weight` or `linux_weight`.

USB serial output at 115200 baud reports FPS, zoom and frame timing once per
second. On Tab5, atlas frame time includes the wait for VSync, and DMA wait
is the time the CPU spends waiting for an outstanding strip copy.
`tab5_profile` runs the live vector workload and the opcode stress test.

The [performance report](docs/performance.md) includes native and Tab5
profiling commands, function timings, and measurements of hardware fills.

### Prismatic Drift

A full-screen Tab5 kaleidoscope with fluid, morphing ribbons and four
continuously blended palettes. The procedural renderer writes directly to
the panel over DMA. USB serial reports FPS at 115200 baud.

```powershell
pio run -e tab5_psychedelic -t upload
```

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

The CLI accepts `input.bin output.ppm width height`. With the PlatformIO Windows build, invoke `.pio/build/windows_cli/program.exe`. The native build uses `.pio/build/native/program`. A 1280×720 render uses the same bytecode with a centered viewBox and preserved aspect ratio. PPM is written as binary P6 RGB888. The 4096² image is about 48 MiB before compression.

## Runtime integration

Put `include/kehmra.h`, `include/video.h`, and `include/kehmra_font_data.h` in your include path. In **exactly one** C translation unit:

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
│   ├── kehmra.h               Vector VM and drawing API
│   ├── kehmra_font_data.h     Generated ASCII outline font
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

The v1.0 ABI defines 24 opcodes, including `DrawString` with a built-in font.
The SVG compiler handles line, rectangle, circle, ellipse, polyline, polygon
and path with both fill rules, plus plain `<text>` using the built-in font. It normalizes absolute and relative
M/L/H/V/C/S/Q/T/A/Z commands. The runtime supports round strokes, framebuffer
clipping, solid ARGB paint and centered uniform viewBox mapping. The SVG
subset is described in the [bytecode and loader reference](docs/bytecode.md).

See [architecture](KEHMRA.md), [bytecode ABI](docs/bytecode.md), [tests](docs/testing.md), and [verification](docs/verification.md).
