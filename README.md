<p align="center"><img src="design/khemra_logo.png" width="320" alt="KEHMRA logo"></p>

# KEHMRA

## License — MIT

KEHMRA is free to use, modify, distribute and commercialize under the [MIT License](LICENSE), including in closed-source products. Retain the copyright and permission notices as required by MIT. Third-party components retain their own licenses.

### A little request from the creator

<img src="license/crown.svg" alt="Vincent Teuben's original crown" width="100">

If KEHMRA becomes part of your creation, I kindly ask you to display my original crown somewhere in your product, splash screen or About page, and credit me by name.

This is a personal request, not a licensing requirement.

Build whatever you dream of. Just leave a little sparkle.

**Vincent Teuben**  
vincentteuben@gmail.com

Original artwork: [SVG](license/crown.svg) · [PNG](license/crown.png). See [attribution and project policy](license/ATTRIBUTION.md).

Portable C++ SVG renderer, using RASTA's read-only Display ABI. No bytecode, virtual machine, platform demo or embedded font interpreter.

```cpp
#include "kehmra.h"
// Display& display: your RGBA8888 RASTA display implementation.
Kehmra svg(display);
display.clear(0xFFFFFFFF);
const char image[] = "<svg viewBox='0 0 64 64'><circle cx='32' cy='32' r='20' fill='red'/></svg>";
auto status = svg.render_svg(image, sizeof(image)-1);
```

Direct API: begin_path, move_to, line_to, quadratic_to, cubic_to, close_path, draw_path; line, rect, ellipse and circle. Paint is passed explicitly. SVG input is parsed directly using TinyXML2 10.0.0. No offline compilation is needed.

## Render output

<p align="center"><img src="test/RGBA8888/acceptance.png" width="320" alt="KEHMRA crown render output"></p>

## Pixels
RGBA8888 (32 bits), straight alpha, numeric value 0xRRGGBBAA; byte storage is owned by Display (RASTA specifies big-endian byte order). Red is 0xFF0000FF, transparent black 0x00000000. Source-over alpha, 6x6 coverage; opaque spans use Display's accelerated fill_span/fill_rect. Other display formats are rejected. An ESP32 display may convert to RGB565 at presentation time; a full 1280x720 RGBA buffer uses 3.52 MiB.

## SVG subset
Root viewBox or numeric width/height, xMidYMid meet, groups, paths (M/L/H/V/Q/T/C/S/A/Z, relative and absolute), line, rect, circle, ellipse, polygon/polyline, solid colors, fill/stroke opacity, nonzero/evenodd, round joins/caps, inherited style and similarity transforms. Transformed ellipses, rounded rectangles, gradients, filters, masks, clipping, CSS classes, text, complex opacity and other features are not supported. Errors are returned; partial drawing is possible. The existing polygon scanline and Bézier algorithms remain inside KEHMRA because RASTA currently lacks generic polygon fills. TinyXML2 and standard C++ containers allocate memory; ESP32 hardware performance is not yet verified.

## Build and tests

Install PlatformIO Core, then run from the repository root:

```sh
pio test -e windows_x86
```

Windows uses the PlatformIO-managed MinGW toolchain. Linux: `pio test -e linux_x86` (requires system GCC).
The experimental iPad environment is invoked by `./build.sh` (equivalent to `pio test -e ipad`). It requires a working PlatformIO installation and native-compatible compiler/runner; a-Shell WebAssembly compatibility is not verified. CMake remains an optional fallback.

GoogleTest and the pinned RASTA/TinyXML2 dependencies are used with the existing PNG regression suite. RASTA is read-only. Each visual test has its own CPP and PNG in test/RGBA8888.

### Performance

The RGBA8888 performance test reports completed calls in approximately one
second of measured execution time per public operation on a 64x64 memory
display. Path setup is excluded from timed intervals; short operations may
include clock overhead. Construction/destruction are measured together.
The SVG benchmark parses and renders a small circle. Numbers are diagnostic,
not fixed speed thresholds. The test runs automatically with PlatformIO.

### TAB5 hardware benchmark

Connect the M5Stack TAB5 by USB and run `pio test -e tab5 -v`.
The Unity serial test uses the same benchmark core and 64x64 framebuffer as
Windows, without LCD or PNG tests. The verbose flag displays serial counts.
For compile-only validation: `pio test -e tab5 --without-uploading --without-testing`.

## Vector text

`gfx.text(100, 100, "Hello World!", 48, 0x000000FF);` draws scalable ASCII outlines from `design/kehmra-font.svg`, with the same anti-aliasing as other paths. Coordinates denote the left edge and baseline, size is nominal em height, and advance is fixed at one em (no kerning). Newlines advance 1.25 em. `Kehmra::text_width` returns the widest line advance. Non-ASCII bytes fall back to `?`. No external font runtime is needed.
