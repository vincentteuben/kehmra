# KEHMRA v1.0 bytecode ABI

Raw stream, no file header/magic, no padding, 8-bit opcode followed immediately by its arguments. All multibyte values are little-endian. `F32`: IEEE-754 binary32; `I32`: two's-complement signed 32-bit; `U32`: unsigned 32-bit; `COLOR`: U32 straight ARGB8888; `BOOL`: U8 0/1; `POINT`: F32 x, F32 y. `END` must be the final byte. Unknown opcodes are rejected. Coordinates are absolute user units unless stated otherwise.

| Hex | Instruction | Arguments | Bytes incl. opcode |
|---|---|---|---:|
| `0x00` | Clear | COLOR color | 5 |
| `0x01` | SetPixel | I32 x, I32 y, COLOR | 13 |
| `0x02` | DrawLine | F32 x1,y1,x2,y2 | 17 |
| `0x03` | DrawRectangle | F32 x,y,w,h | 17 |
| `0x04` | DrawCircle | F32 cx,cy,r | 13 |
| `0x05` | DrawEllipse | F32 cx,cy,rx,ry | 17 |
| `0x06` | DrawPolyline | U32 n, POINT[n] | 5+8n |
| `0x07` | DrawPolygon | U32 n, POINT[n] | 5+8n |
| `0x08` | DrawPath | — | 1 |
| `0x09` | BeginPath | — | 1 |
| `0x0A` | MoveTo | F32 x,y | 9 |
| `0x0B` | LineTo | F32 x,y | 9 |
| `0x0C` | QuadraticTo | F32 cx,cy,x,y | 17 |
| `0x0D` | CubicTo | F32 c1x,c1y,c2x,c2y,x,y | 25 |
| `0x0E` | ClosePath | — | 1 |
| `0x10` | SetFillColor | COLOR | 5 |
| `0x11` | SetStrokeColor | COLOR | 5 |
| `0x12` | SetStrokeWidth | F32 width | 5 |
| `0x14` | SetFillRule | U8 (0 nonzero, 1 evenodd) | 2 |
| `0x17` | SetFillEnabled | BOOL | 2 |
| `0x18` | SetStrokeEnabled | BOOL | 2 |
| `0x34` | SetViewBox | F32 x,y,w,h | 17 |
| `0x35` | DrawString | F32 x,baseline_y,size, U32 n, UTF-8 bytes[n] | 17+n |
| `0xFF` | EndOfStream | — | 1 |

The 24 opcode values and their operand layouts are fixed for v1.0. All other
values are reserved and return `K_ERR_OPCODE`. Existing streams keep their
wire format. A container or protocol that carries streams can identify the ABI
version separately. `kehmra_execute` takes the stream's exact byte length.

On success the reported offset is the stream's byte length. An invalid or
truncated instruction reports its starting offset. A stream that ends between
instructions without `END` reports its byte length with `K_ERR_END`.
Trailing bytes report `K_ERR_END` at the `END` opcode. An `END`-only stream
is valid and leaves the target as supplied by the caller.

## Default graphics state

Fill black enabled; stroke black disabled; width 1; nonzero fill; no viewport mapping (identity); empty path. A stream does not automatically clear the video target. Use `Clear` explicitly. `DrawLine` is stroke-only; enable stroke before calling. Rect/circle/ellipse/polyline/polygon and DrawPath use active fill/stroke. Polyline/open path fill is implicitly closed, while stroke stays open. Polygon and ClosePath close stroke edges. `SetPixel` and `Clear` are independent of fill/stroke and viewBox.

`BeginPath` discards previous path geometry. MoveTo starts a subpath. Segments
use the current point. After ClosePath, a segment starts a new subpath at the
closed subpath's start. DrawPath keeps the path, allowing redraw with another
paint. Geometry is transformed when appended. Call BeginPath before changing
the viewBox if a subpath exists. ViewBox dimensions must be positive. The
mapping is a centered, uniform fit to the framebuffer.

Geometry arguments must be finite and at most 10⁸ in absolute value. Negative
widths, heights and radii return `K_ERR_VALUE`. A rectangle or ellipse with a
zero dimension draws nothing. A zero stroke width disables visible stroke.
See [the rasterization contract](../KEHMRA.md#3-rasterization-contract) for
coverage and callback behavior, and [the opcode tests](testing.md#opcode-coverage)
for the exact reference image for each instruction.

## DrawString

The coordinates locate the left baseline in user units. `size` is the nominal
font size and must be positive and finite. The current viewBox applies to both
the baseline and the size. Text uses the current fill paint and fill enable
flag. Glyph contours use nonzero winding. Each instruction preserves the
current path and paint settings.

The font stores all ASCII slots from 0x20 through 0x7F, including a space and
an empty DEL slot. Each unsupported UTF-8 character or invalid byte appears
as `?`. LF, CR and CRLF start a new line with a baseline step of 38/32 times
the font size. Tabs advance four spaces. The byte count excludes any
terminating NUL.

## SVG loader

The loader supports a root SVG with a viewBox (or numeric width and height), groups, seven basic shape types and plain text. Lengths accept numbers or px. Paint properties may be inherited or set through inline styles. The runtime implements round strokes. Set `stroke-linecap="round"` and `stroke-linejoin="round"` explicitly wherever relevant. Root aspect ratio is centered meet. A viewBox is mandatory when width and height are given in other units.

Path M/L/H/V/C/S/Q/T/A/Z commands support absolute and relative values, repeated parameter sets, and reflected smooth controls. The loader approximates elliptical arcs with cubic segments no larger than 90°. Arc flags must be separated numeric tokens. Stylesheets, general transforms, rounded rects, gradients, filters, masks, clipping paths, nested SVGs, markers, and group opacity are out of scope.

A plain `<text x="16" y="68" font-size="48" fill="#2255aa">Hello World!</text>`
emits a `DrawString` (`0x35`) using the built-in ASCII font. `x` and `y` are
single left-baseline coordinates defaulting to zero. `font-size` defaults to 16.
Text inherits `font-size`, `fill` and `fill-opacity`. It accepts translation
and positive uniform scaling via matrices. It uses the built-in font for any
`font-family`. The loader replaces tabs and newlines with spaces and trims
and collapses spaces unless `xml:space="preserve"` applies. Nested text elements,
strokes, custom glyph positioning, font variants and other anchors are out of scope.
