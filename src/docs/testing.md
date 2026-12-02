# Black-box testing

## Execution

Run `pio test -e windows_x86` on Windows or `pio test -e linux` on Linux. Windows uses PlatformIO's bundled MinGW/GCC. Linux uses the system compiler. The Unity VM tests do not need SDL3. The `native` environment is also available for CLI builds and tests on hosts with GCC on PATH.

The repository's `.gitattributes` marks `.bin` fixtures and `.ppm` reference images as binary so Windows checkouts preserve their exact bytes even when `core.autocrlf` is enabled. The Windows build also enables MinGW's C99 printf support for `%zu` size values.

`pio test -e native` runs the Unity C tests. `python tools/run_tests.py` runs the same C test functions with a standalone adapter and then the Python loader integration checks. Run from the repository's `src` folder, which contains `platformio.ini`; C tests also search parent directories for fixtures when executed from the PlatformIO build directory. No Python or image libraries are needed to run the C tests.

## Continuous integration

GitHub Actions runs `.github/workflows/tests.yml` on every push to any branch and on every pull request. The workflow lives at the repository root as required by GitHub; its test commands run inside `src`. You can also start it manually from the repository's **Actions → Tests → Run workflow** page.

The workflow runs the complete standalone suite with GCC, Clang, and Clang with AddressSanitizer and UndefinedBehaviorSanitizer. Every job includes the C tests, pixel-exact reference comparisons, independent logo oracle, and SVG loader integration checks. Sanitizer findings fail the job. No reference images are regenerated during CI. Visual regression failures are uploaded as artifacts for seven days when the C tests produce `test/output/` files.

A Windows job additionally builds the default PlatformIO target, executes the Unity C tests with `pio test -e windows_x86`, and runs the standalone C suite plus SVG integration checks using the GCC executable from PlatformIO's downloaded MinGW package.

The loader checks also compare nested translate/matrix transforms with independently specified coordinates, reject skew/non-uniform transforms and CSS transforms, check SVG text bytes and pixels against independent expectations, verify that `assets/crown.bin` matches `design/crown.svg`, and render the crown at 1280×720. The Windows job additionally renders the crown through both the PlatformIO and direct-GCC modes of `tools/render_crown.py` and uploads its PNG as the `crown-1280x720` artifact.

These checks run after pushing to GitHub; local commits alone do not start GitHub Actions.

## Inputs and references

Each opcode golden test reads a raw little-endian `.bin` fixture, calls
`kehmra_execute`, records RGB888 video callbacks, and compares every pixel of
the P6 reference. The C tests exercise the public API and check callback
bounds. The references include 28 images at 64×64, `Hello World!` at 320×112,
and the original logo at 4096×4096. The large logo test uses about 96 MiB of
host memory for its framebuffer and reference.

| Fixture(s) | Purpose |
|---|---|
| clear, pixel | Clear, ARGB, signed I32 and boundaries |
| line, line_diagonal | Horizontal and diagonal stroke |
| rectangle, circle, ellipse | Basic primitives |
| polyline, polygon, concave | Point arrays and concavity |
| quadratic, cubic, filled_path | Curve subdivision and fills |
| evenodd, nonzero, nonzero_hole | Same/opposite winding compound paths |
| clipping, viewbox, sample_edges | Clipping, centered uniform mapping, half-pixel edges and strips between sample centers |
| draw_string, draw_string_viewbox, hello_world | Colored glyphs, counters and descenders, multiline layout, viewBox scaling, clipping, alpha, pixel-only output and the exact `Hello World!` phrase |
| state, alpha | Color, enabled state, width, overlap, transparent paint |
| open_fill, closed_stroke, empty, path_lifetime, end_only | Path semantics and untouched framebuffer on END |
| logo | Original logo, 4096×4096, exact pixel match |

Additional C tests cover pixel-only and span-only backends, including rectangle output with and without the bulk rectangle callback. A fractional rectangle checks alpha coverage on both axes, matching output across backends, and filtered RGB masks. Tests also cover the independent logo geometry oracle, invalid and truncated instructions, invalid numeric values, path errors, geometry limits, state reset, and every strict prefix of the 1,386-byte logo stream. Font tests check all 96 glyph slots, UTF-8 fallback, line layout, kerning, RGB subpixel masks, and malformed `DrawString` instructions. Both the opcode and `kehmra_draw_string` are checked against the same `Hello World!` reference. The 62 C tests cover all six public VM functions, including all status messages from `kehmra_error`.

## Opcode coverage

The standalone suite runs `python tools/create_fixtures.py --check-opcodes`
as part of its checks. It compares the public enum and documentation with the
fixed opcode list. An independent decoder checks the fixed bytes and the
presence of the intended instruction in each named fixture. The C tests
render those fixtures and compare every pixel against the corresponding PPM.
Path and paint instructions share fixtures where their effect is visible.

| Opcode | Instruction | Reference in `test/reference` |
|---|---|---|
| 00 | Clear | `clear.ppm` |
| 01 | SetPixel | `pixel.ppm` |
| 02 | DrawLine | `line.ppm` |
| 03 | DrawRectangle | `rectangle.ppm` |
| 04 | DrawCircle | `circle.ppm` |
| 05 | DrawEllipse | `ellipse.ppm` |
| 06 | DrawPolyline | `polyline.ppm` |
| 07 | DrawPolygon | `polygon.ppm` |
| 08 | DrawPath | `filled_path.ppm` |
| 09 | BeginPath | `path_lifetime.ppm` |
| 0A | MoveTo | `filled_path.ppm` |
| 0B | LineTo | `closed_stroke.ppm` |
| 0C | QuadraticTo | `quadratic.ppm` |
| 0D | CubicTo | `cubic.ppm` |
| 0E | ClosePath | `closed_stroke.ppm` |
| 10 | SetFillColor | `state.ppm` |
| 11 | SetStrokeColor | `state.ppm` |
| 12 | SetStrokeWidth | `state.ppm` |
| 14 | SetFillRule | `evenodd.ppm` |
| 17 | SetFillEnabled | `state.ppm` |
| 18 | SetStrokeEnabled | `state.ppm` |
| 34 | SetViewBox | `viewbox.ppm` |
| 35 | DrawString | `hello_world.ppm` |
| FF | EndOfStream | `end_only.ppm` |

## Reference provenance

- Twelve analytically generated goldens cover clear, pixel, rectangle, clipping, viewbox, evenodd, nonzero, nonzero_hole, alpha, empty, end_only and sample_edges. The Python oracle defines expected rectangles, pixels and colors independently.
- The other 18 exact goldens freeze reviewed engine output. The logo and supported SVG-shaped fixtures were independently compared with CairoSVG/Cairo. `svg-oracle-results.json` records those comparisons. The native logo and text previews, including `Hello World!`, were visually inspected.
- The independent `reference/independent/logo_cairo.ppm` is a thresholded Cairo render of the original SVG (white background). An additional C acceptance test compares binary coverage with this independent oracle, requiring at most 2000 differing pixels and IoU at least 0.9995. That tolerance is ONLY for the independent cross-rasterizer geometric test; exact regression goldens still allow **zero** differing RGB pixels. Cairo antialiasing/coverage/edge rules and curve flattening differ from KEHMRA, so exact agreement between the two rasterizers is not required.
- The original logo bytecode is generated by a separate narrow fixture writer for M/L/C/Z and circles. The real SVG loader is independently checked to produce identical bytes and a pixel-exact 4096×4096 render. All 16 small SVG inputs also have exact end-to-end comparisons; relative/smooth/arc normalization and unsupported features are separately checked.

## Failure artifacts

An exact golden mismatch writes `test/output/<name>.actual.ppm` and `<name>.diff.ppm`. Red pixels indicate mismatches; gray represents unchanged pixels. The reference stays in `test/reference/`. Failure output reports the number of differing pixels and first differing coordinate. Output files are ignored by Git. The header must be exactly the fixture P6 format (no comments or arbitrary whitespace); the test is not a general PPM parser.

## Updating references intentionally

Do not change PPMs merely to make tests pass. Run `python tools/create_fixtures.py` to regenerate the bytecode/SVG fixtures only. Existing PPMs are never overwritten by the script. Initial creation of a *missing* baseline can be requested explicitly:

```sh
python tools/create_fixtures.py --initial-goldens build/kehmra
```

Use the Windows executable path on Windows. To approve a changed visual contract, review the actual/diff images, move the old reference aside, and intentionally create the replacement. `python tools/check_svg_oracle.py` performs an optional independent visual check and outputs JSON (requires CairoSVG, Pillow, NumPy and SciPy; not part of runtime or standard test dependencies). `--write-missing-logo-oracle` generates the independent oracle only when absent. Review all new references before committing. `reference-sha256.txt` records the shipped reference bytes; use it for integrity, not auto-approval of changes.
