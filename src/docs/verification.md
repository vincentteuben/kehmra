# Verification record — 1 December 2026

Executed in a Linux x86-64 native build environment against the final source in this archive.

| Check | Result |
|---|---|
| GCC 14.2.0, C99, `-O2 -Wall -Wextra -Werror -ffp-contract=off` | 46/46 C tests passed; loader checks passed |
| Clang 17.0.0, same flags | 46/46 C tests passed; loader checks passed |
| Clang ASan + UBSan, `-O1` | 46/46 C tests passed; no sanitizer report |
| Logo, exact 4096×4096 comparison | 0 / 16,777,216 differing pixels in both compilers |
| Logo, independent thresholded Cairo render | 1,248 / 16,777,216 different binary pixels; IoU 0.9997507597 |
| Loader vs independent logo bytecode | Identical 1,386-byte stream |
| End-to-end SVG renders | 17/17 exact matches, plus relative/smooth/arc and rejection checks |
| Original SVG integrity | SHA-256 `b12455f6b69a64f0e4d16cc941905463e756fb6aebea3e38693745f14585b0ff` matches uploaded file |

The GCC and Clang optimized logo runs took approximately 23.7 ms and 17.7 ms of process CPU time respectively on this host (VM + RGB888 adapter, including Clear, excluding PPM I/O). 13,693 span calls, no individual pixel calls for the logo. Measurements are single runs, not a calibrated hardware benchmark. The 50 FPS ESP32-P4 goal remains unverified.

The independent oracle used CairoSVG 2.8.2, Cairo 1.18.4, Pillow 12.3.0, NumPy 2.3.5 and SciPy 1.17.0. Of the 1,248 binary differences, 1,246 lie within a 3-pixel morphological boundary band of the Cairo silhouette; two lie outside. No claim is made that the independent renderer and KEHMRA have identical rasterization semantics. The exact golden has zero differences in all executed C runs. See `svg-oracle-results.json` for the individual shapes.

## Not verified here

PlatformIO itself could not be installed in this environment (package retrieval unavailable). The supplied `platformio.ini` targets Native with Unity; the exact same test functions were compiled and executed via the standalone assertion adapter. Windows, actual Unity/PlatformIO integration and ESP32-P4 device execution remain to be verified on their respective environments. A prior full design file and the user's existing video stub were not available as raw files; the recovered 23-opcode list and video interface were used and remaining details are documented as decisions in `KEHMRA.md`.

## Reproduction

- `python tools/run_tests.py --cc gcc`
- `python tools/run_tests.py --cc clang`
- `python tools/run_tests.py --cc clang --sanitize --skip-loader`

The corresponding full console outputs are in `gcc-tests.log`, `clang-tests.log` and `sanitizer-tests.log`. The independent PPMs and exact references are included; use `reference-sha256.txt` to verify their integrity.
