# Black-box testing

## Execution

On Windows, run `pio run -e windows_x86` and `pio test -e windows_x86`. This default environment installs its own MinGW/GCC compiler through PlatformIO. The `native` environment uses the system compiler instead, and is suitable for Linux/macOS or a Windows host where GCC is already on PATH.

The repository's `.gitattributes` marks `.bin` fixtures and `.ppm` reference images as binary so Windows checkouts preserve their exact bytes even when `core.autocrlf` is enabled. The Windows build also enables MinGW's C99 printf support for `%zu` size values.

`pio test -e native` runs the Unity C tests. `python tools/run_tests.py` runs the same C test functions with a standalone adapter and then the Python loader integration checks. Run from the repository's `src` folder, which contains `platformio.ini`; C tests also search parent directories for fixtures when executed from the PlatformIO build directory. No Python or image libraries are needed to run the C tests.

## Continuous integration

GitHub Actions runs `.github/workflows/tests.yml` on every push to any branch and on every pull request. The workflow lives at the repository root as required by GitHub; its test commands run inside `src`. You can also start it manually from the repository's **Actions → Tests → Run workflow** page.

The workflow runs the complete standalone suite with GCC, Clang, and Clang with AddressSanitizer and UndefinedBehaviorSanitizer. Every job includes the C tests, pixel-exact reference comparisons, independent logo oracle, and SVG loader integration checks. Sanitizer findings fail the job. No reference images are regenerated during CI. Visual regression failures are uploaded as artifacts for seven days when the C tests produce `test/output/` files.

A Windows job additionally builds the default PlatformIO target, executes the Unity C tests with `pio test -e windows_x86`, and runs the standalone C suite plus SVG integration checks using the GCC executable from PlatformIO's downloaded MinGW package.

The loader checks also compare nested translate/matrix transforms with independently specified coordinates, reject skew/non-uniform transforms and CSS transforms, verify that `assets/crown.bin` matches `design/crown.svg`, and render the crown at 1280×720. The Windows job additionally executes `tools/render_crown.py` end to end and uploads its PNG as the `crown-1280x720` artifact.

These checks run after pushing to GitHub; local commits alone do not start GitHub Actions.

## Inputs and references

Each golden test reads a raw little-endian `.bin` fixture, calls only `kehmra_execute`, records RGB888 video callbacks, and compares all pixels of the P6 reference. No SVG loader, internal geometry functions or shared opcode serializer are called from the C golden tests. Each callback checks bounds before writing. There are 24 small 64×64 fixture images plus the 4096×4096 original logo. The full 4096² test allocates about 96 MiB of native RGB/reference memory (more on failure for the diff); it is a host acceptance test, not intended for the ESP32.

| Fixture(s) | Purpose |
|---|---|
| clear, pixel | Clear, ARGB, signed I32 and boundaries |
| line, line_diagonal | Horizontal and diagonal stroke |
| rectangle, circle, ellipse | Basic primitives |
| polyline, polygon, concave | Point arrays and concavity |
| quadratic, cubic, filled_path | Curve subdivision and fills |
| evenodd, nonzero, nonzero_hole | Same/opposite winding compound paths |
| clipping, viewbox | Clipping and centered uniform mapping |
| state, alpha | Color, enabled state, width, overlap, transparent paint |
| open_fill, closed_stroke, empty, path_lifetime | Path semantics |
| logo | Original logo, 4096×4096, exact pixel match |

Additional C tests cover a pixel-only backend, span-only backend, independent logo geometry oracle, invalid/truncated opcodes, invalid flag/rule/value, NaN and infinity, path errors, geometry limits, state reset and every strict prefix of the 1,386-byte logo stream. 46 C tests total.

## Reference provenance

- **10 analytically generated goldens**: clear, pixel, rectangle, clipping, viewbox, evenodd, nonzero, nonzero_hole, alpha, empty. These are created by an independent Python pixel oracle with explicit expected rectangles/pixels/colors.
- The other 15 exact goldens are the initial engine's output, not an independent mathematical proof of rasterization. The logo and supported SVG-shaped fixtures were independently compared with CairoSVG/Cairo. `svg-oracle-results.json` records those comparisons. The native logo preview was visually inspected.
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
