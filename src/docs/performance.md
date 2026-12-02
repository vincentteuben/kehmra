# KEHMRA v1.0 performance

## Reproduce the profile

From the project directory on Windows, build and run the native MinGW executable.

```powershell
pio run -e windows_profile
.\.pio\build\windows_profile\program.exe
```

On Linux or macOS with GCC or Clang on PATH, use the system compiler target.

```sh
pio run -e native_profile
./.pio/build/native_profile/program
```

For the Tab5, upload the profiler and open the serial monitor.

```sh
pio run -e tab5_profile -t upload
pio device monitor -e tab5_profile --baud 115200
```

The board profiles automatically after boot. Send a lowercase `p` in the
serial monitor to start another run. `windows_render_benchmark` runs the
unmodified vector animation. `tab5_render_benchmark` runs the atlas-backed
demo described below.

Each profile uses 48 evenly spaced camera positions over the full Render
Flight route and 48 frames of a separate stress scene. Render Flight uses
the original text, vector logos and camera pan/zoom. The stress scene draws
twelve groups of text and stroked and filled primitives at each position,
and the build checks that its bytecode executes all 24 opcodes. Both scenes
use a 1280×512 RGB565 viewport and render again on every frame.

The profiler ranks functions by **self time** per frame, excluding nested
measured functions. Total time includes nested functions. For example,
`k_draw_text` includes curve subdivision and rasterization in its total,
and `k_scan` includes its span callbacks. `present` measures submission
and any caller wait while the PPA transfer can overlap CPU work. Wall time
includes bytecode assembly, rendering, buffer flushes and the final wait.
The native profiler uses an in-memory framebuffer and excludes display
presentation. The Tab5 timing includes presentation to its 1280×720 panel.

## Results

Measured on Windows/MinGW GCC 5.1 and a physical M5Stack Tab5 on 2 December
2026. Windows final numbers are the median of five profiles. Tab5 numbers
are per run. Baseline is the previous scanline renderer and Tab5 PPA
rotation pipeline, measured with the same workloads.

| Target and workload | Baseline ms/frame | Final ms/frame | Improvement |
|---|---:|---:|---:|
| Windows Render Flight | 0.97 | 0.85 | 1.14× |
| Windows opcode stress | 3.37 | 2.59 | 1.30× |
| Tab5 Render Flight | 142.59 | 73.59 | 1.94× |
| Tab5 opcode stress | 458.50 | 227.03 | 2.02× |

Tab5 throughput rose from **7.01 to 13.59 FPS** on the fixed camera route
and from **2.18 to 4.40 FPS** on opcode stress. Render Flight and opcode
stress each ran without overflowing the 16,384-entry scanline buffer.

The live vector Tab5 animation with its HUD reached **9.8–17.2 FPS**
with a median of **11.9 FPS** over 43 serial samples. The median PPA
rotation and display write took 34.68 ms and overlapped rendering.

### Functions with the highest self time

These are milliseconds per frame from representative final runs.

| Scope | Windows Flight | Windows stress | Tab5 Flight | Tab5 stress |
|---|---:|---:|---:|---:|
| `k_scan`, including span callbacks | 0.20 | 0.55 | 10.69 | 43.94 |
| `k_cubic`, curve subdivision | 0.11 | 0.36 | 19.00 | 47.30 |
| `k_font_glyph`, outline decoding and mapping | 0.12 | 0.51 | 12.15 | 48.85 |
| `k_draw`, fill edge construction | 0.06 | 0.21 | 6.45 | 22.83 |
| `k_draw`, stroke edge construction | — | 0.16 | — | 25.41 |
| Sort edges by first row | 0.11 | 0.46 | 1.90 | 8.56 |
| Video flush to PSRAM | — | — | 17.39 | 18.01 |
| `kehmra_execute`, bytecode and uninstrumented work | 0.21 | 0.21 | 0.98 | 1.29 |

Curve subdivision is the largest remaining KEHMRA cost in the Tab5 flight.
In stress, glyph outline processing and curve subdivision together cost
about 96 ms per frame. Scan conversion is the next major cost on both
targets. On the Tab5, writing the completed RGB565 image is the largest
remaining cost in the video adapter.

## Tab5 renderer and compiler checks

- The scan converter maps intersections to clipped integer boundaries. It
  uses a precise double calculation near pixel centers and groups crossings
  that enclose no samples. Tab5 Flight scan time fell from 37.91 to 10.69
  ms per frame. A pixel-edge reference checks the sample rule on both sides
  of a pixel center.
- Bézier subdivision avoids division on the Tab5. The MinGW x87 build uses
  projection, which was faster in that build. Glyph mapping validates the
  bounds once per outline. Stroke generation reuses offsets for round caps
  and joins with the same radius.
- The video adapter records spans in paint order, builds blocks of 16
  scanlines in internal RAM, and copies each block to PSRAM using AXI GDMA.
  The renderer falls back to CPU copies if DMA is unavailable or fails its
  startup pixel check. Flight video flush fell from 38.79 to 17.39 ms.
  [Espressif asynchronous memory copy documentation](https://docs.espressif.com/projects/esp-idf/en/v5.5.5/esp32p4/api-reference/system/async_memcpy.html)
- Before the GDMA change, the same Tab5 sources ran at 105.30 ms/frame in
  Flight and 296.46 ms/frame in stress with the board default `-Os`.
  With `-O3` they ran at 88.73 and 256.88 ms/frame. The Tab5 benchmark
  environments use `-O3` for project sources. `-ffp-contract=off` stays
  enabled, and MinGW stays on `-O2`.

### PPA clear and fill

Each direct fill benchmark ran 12 fills to the same aligned RGB565 PSRAM
buffer. The test read back every pixel, including outside the rectangle.

| Fill rectangle | CPU direct | PPA |
|---|---:|---:|
| 128×64 | 0.054 ms | 0.119 ms |
| 512×256 | 4.417 ms | 0.822 ms |
| 1280×512 | 22.454 ms | 3.861 ms |

A clear-only frame took 14.02 ms through staged scanlines and 3.81 ms
through PPA. The Tab5 driver uses PPA for a solid full frame. In mixed
frames, clear and rectangle fills are combined with other drawing in RAM
to write PSRAM once. The PPA also rotates the completed image and writes
the native display buffer while the CPU prepares the next frame.
[Espressif PPA documentation](https://docs.espressif.com/projects/esp-idf/en/release-v5.5/esp32p4/api-reference/peripherals/ppa.html)

## Tab5 atlas demo

`tab5_render_benchmark` rasterizes the six fixed panels once at twice their
world resolution using KEHMRA. Their RGB565 colors are stored as vertical
runs. Each frame resamples those runs for the current camera, writes blocks
in the native orientation, and starts the transfer on the panel's VSync.
The LCD DMA copies one block while the CPU assembles the next. The viewport
remains 1280×512 and follows the original camera path. On the tested Tab5,
the atlas took about 2.2 seconds to build and used 371 KiB for the runs and
column indexes. [Espressif MIPI DSI documentation](https://docs.espressif.com/projects/esp-idf/en/release-v5.5/esp32p4/api-reference/peripherals/lcd/dsi_lcd.html)

The synchronized demo reached **62.1–63.1 FPS** with a median of **63.1 FPS**
across 42 one-second samples after startup on the original 40.8-second
route. The current demo runs the same six stops in 19.2 seconds and
concentrates the movement in the middle of each transition. The previous
live-vector demo had a median of 11.9 FPS.

The atlas accelerates this static scene. The `tab5_profile` target still
executes and rasterizes bytecode on each frame to measure the VM.
