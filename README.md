<p align="center">
  <img src="design/khemra_color.svg" alt="KEHMRA logo" width="220">
</p>

# KEHMRA

**A portable 2D graphics virtual machine in C99.**

[![Tests](https://github.com/vincentteuben/kehmra/actions/workflows/tests.yml/badge.svg)](https://github.com/vincentteuben/kehmra/actions/workflows/tests.yml)

KEHMRA executes compact bytecode to draw vector graphics through a hardware-independent video interface. The single-header runtime has no third-party runtime dependencies. An offline Python compiler converts a supported subset of SVG into bytecode.

## Features

- 24 bytecode opcodes for shapes, paths, text, paint, and drawing state.
- Lines, rectangles, circles, ellipses, polygons, and quadratic and cubic curves.
- Solid ARGB paint, alpha blending, both fill rules, framebuffer clipping, and aspect-preserving viewBox mapping.
- Pixel-exact visual regression tests, an independent logo oracle, and SVG loader integration checks.

The bytecode ABI is **v1.0**. The SVG compiler supports a defined subset, including plain text with the built-in ASCII font. See the [full documentation](src/README.md#scope) for details.

## Get started

Open **`src/`** as the PlatformIO project; its configuration is **[`src/platformio.ini`](src/platformio.ini)**.

From `src/`, build the crown animation with `pio run -e linux`, `pio run -e windows_x86`, or `pio run -e TAB5`. The desktop targets require the SDL3 development files. The [build instructions](src/README.md#quick-start-platformio--vs-code) show how to configure SDL3, start the desktop app, and run the Unity tests.

With Python 3 and GCC, the same test suite can run without PlatformIO:

```sh
cd src
python3 tools/run_tests.py
```

GitHub Actions runs the complete test suite on every push and pull request with GCC, Clang, and Clang with AddressSanitizer and UndefinedBehaviorSanitizer.

## Render the crown

From `src/`, run `python tools/render_crown.py --open`. This builds the host CLI, compiles the original `design/crown.svg`, renders it with KEHMRA at **1280×720**, and writes `src/build/crown.png` and `src/build/crown.ppm`. Use `--cc gcc` to build directly with an installed GCC. On Windows, `--open` displays the PNG in your image viewer.

## Documentation and design

- [Usage and runtime integration](src/README.md)
- [Architecture](src/KEHMRA.md)
- [Bytecode reference](src/docs/bytecode.md)
- [Testing and visual references](src/docs/testing.md)
- [Verification evidence](src/docs/verification.md)
- [Original SVG logos and designs](design/)

The source project, tools, fixtures, and reference images live in `src/`. Original artwork lives in `design/`.
