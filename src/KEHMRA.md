# KEHMRA — Project Design Document

**Bytecode ABI v1.0**

## 1. Purpose

KEHMRA is a portable 32-bit 2D vector graphics VM for primitives, paths, and text. The offline SVG compiler is one source of bytecode. Applications can also produce streams directly using the [fixed opcode layout](docs/bytecode.md).

## 2. Layering

```text
    SVG file                         other bytecode producers
        │                                     │
        ▼                                     │
    SVG Loader (Python, offline)              │
    parse → normalize → serialize              │
        │                                     │
        └──────────── packed bytecode ────────┘
                          │
                          ▼
                  Renderer / VM
                  fetch / decode / execute
                          │
                          ▼
                  GfxLib geometry
                  flattening → scanline fill / stroke
                          │
                          ▼
                  standalone video.h
                  clear / set_pixel / fill_span / fill_rect
                          │
               ┌──────────┴────────────┐
               ▼                       ▼
          Native RGB888             future device backend
          framebuffer/PPM           ESP32-P4 / Tab5 / FENIX
```

- Renderer and GfxLib reside in `kehmra.h` with the implementation macro pattern. No global mutable runtime state; `kehmra_execute` resets state each invocation.
- `video.h` is deliberately independent of KEHMRA. This bundle provides a compatible interface based on the recovered design; if your existing FENIX/video stub differs, reconcile that header before integrating.
- SVG loading is completely separate, uses Python standard library, and is never needed on the embedded target.
- C99, fixed-width integer types, binary32 bytecode coordinates, ARGB8888 color words, standard C library only (including `libm`). No compiler-specific packed structs or pointer-cast decoding.

## 3. Rasterization contract

User geometry uses IEEE-754 F32 absolute coordinates. Transforms and subdivision use double intermediates. Scan conversion computes clipped integer boundaries, with a double-precision check when a fast intersection is close to a pixel center. Pixel indices are clipped before passing uint16 coordinates to video. The viewport defaults to 1:1 mapping. `SetViewBox(x,y,w,h)` uses uniform fit (meet), centered in the framebuffer. `SetPixel` always uses untransformed screen coordinates.

Pixel sample is `(x+0.5,y+0.5)`. Horizontal scan edges are ignored; nonhorizontal edges participate at `yMin <= sampleY < yMax`. Each filled interval is left-inclusive/right-exclusive. Winding crossings are sorted by x; nonzero or parity determines coverage. Open paths are implicitly closed for fill but not for stroke. Each drawn object's fill is applied before its stroke. No antialiasing in this version. Geometry clipping is against the framebuffer; a viewBox is a mapping, not a second clipping rectangle.

Quadratic and cubic curves use adaptive de Casteljau subdivision in device space. Flatness threshold is 0.125 pixel (configurable via `KEHMRA_FLATNESS`); subdivision fails at excessive depth. Circles and ellipses flatten to polygons with segment count based on the device radius, minimum 12 and maximum 8192; at extreme radii, maximum count takes precedence over the flatness threshold. The stroke is a union of segment rectangles and vertex disks, yielding round caps and round joins, with one coverage application for the entire stroke. Stroke width is in user units; zero disables visible stroke. Drawing a zero-width/height rectangle or zero-radius ellipse does nothing. A zero-length stroked line produces a round dot. Empty paths and empty point arrays are no-ops.

## 4. Video interface

| Member | Contract |
|---|---|
| `width`, `height` | Nonzero `uint16_t` framebuffer size |
| `clear(color)` | Required; replace the entire target with the color (not source-over) |
| `set_pixel(x,y,color)` | At least one of pixel/span is required; source-over draw of one clipped pixel |
| `fill_span(x,y,w,color)` | Preferred fast horizontal draw; positive width, clipped; source-over |
| `fill_rect(x,y,w,h,color)` | Optional source-over fast path for a filled rectangle without stroke. Positive dimensions and clipped coordinates |

Colors are straight ARGB8888 (`0xAARRGGBB`). The engine skips fully transparent drawing (except Clear). Compositing belongs to the backend; the native adapter uses integer source-over on an opaque RGB888 destination, rounded to nearest, and ignores alpha in Clear because its target has no alpha channel. An embedded RGB565 backend can quantize/blend locally. PPM exact references are for the provided RGB888 backend, not a claim that RGB565 preserves all colors.

Video callbacks have no context pointer to retain the previously discussed simple video interface. The demo adapter uses one static framebuffer; an application requiring multiple targets must route callbacks appropriately. The engine is reentrant if the provided video backend and allocator are reentrant.

## 5. Memory and errors

No framebuffer allocation in the runtime. Geometry/path and crossing arrays are allocated on demand with libc `malloc/realloc/free`, released on every return. Maximum points, subpaths and edges per working vector default to 131072 (`KEHMRA_MAX_POINTS`, compile-time configurable); it is not the maximum total simultaneous allocation. Geometry complexity and scanline cost are input dependent. Coordinates read from bytecode must be finite and at most 1e8 in magnitude; transformed points and radii have similar safety bounds. Width/radius cannot be negative. Unknown opcodes, invalid flags, invalid paths, truncation, missing END, trailing bytes and allocation failures return an error with the offending opcode offset. Execution is streaming, not transactional: drawing that preceded a failure remains visible.

This is not a sandbox for adversarial workloads with hard realtime guarantees. Runtime time budgets, deterministic fixed-capacity arenas, and fuzz hardening are later embedded work. Native verification includes truncating the logo at every possible byte and testing bounds via mock callbacks.

## 6. Performance targets

The Tab5 design target is 50 FPS at 1280×720. The
[performance report](docs/performance.md) describes the measured throughput
on the Tab5 and native targets, the remaining costs, and the PPA fill tests.

## 7. Evolution

- The v1.0 bytecode ABI freezes all 24 opcode values and operand layouts. A format or protocol carrying raw streams can record the ABI version in its container.
- Keep the video interface independent and keep reference tests unchanged unless rendering semantics intentionally change and the new reference is reviewed.
