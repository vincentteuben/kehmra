# KEHMRA v0.1 bytecode ABI

Raw stream, no file header/magic, no padding, 8-bit opcode followed immediately by its arguments. All multibyte values are little-endian. `F32`: IEEE-754 binary32; `I32`: two's-complement signed 32-bit; `U32`: unsigned 32-bit; `COLOR`: U32 straight ARGB8888; `BOOL`: U8 0/1; `POINT`: F32 x, F32 y. `END` must be the final byte. Unknown opcodes are rejected. Coordinates are absolute user units unless stated otherwise.

| Hex | Instruction | Arguments | Bytes incl. opcode |
|---|---|---|---:|
| 00 | Clear | COLOR color | 5 |
| 01 | SetPixel | I32 x, I32 y, COLOR | 13 |
| 02 | DrawLine | F32 x1,y1,x2,y2 | 17 |
| 03 | DrawRectangle | F32 x,y,w,h | 17 |
| 04 | DrawCircle | F32 cx,cy,r | 13 |
| 05 | DrawEllipse | F32 cx,cy,rx,ry | 17 |
| 06 | DrawPolyline | U32 n, POINT[n] | 5+8n |
| 07 | DrawPolygon | U32 n, POINT[n] | 5+8n |
| 08 | DrawPath | — | 1 |
| 09 | BeginPath | — | 1 |
| 0A | MoveTo | F32 x,y | 9 |
| 0B | LineTo | F32 x,y | 9 |
| 0C | QuadraticTo | F32 cx,cy,x,y | 17 |
| 0D | CubicTo | F32 c1x,c1y,c2x,c2y,x,y | 25 |
| 0E | ClosePath | — | 1 |
| 10 | SetFillColor | COLOR | 5 |
| 11 | SetStrokeColor | COLOR | 5 |
| 12 | SetStrokeWidth | F32 width | 5 |
| 14 | SetFillRule | U8 (0 nonzero, 1 evenodd) | 2 |
| 17 | SetFillEnabled | BOOL | 2 |
| 18 | SetStrokeEnabled | BOOL | 2 |
| 34 | SetViewBox | F32 x,y,w,h | 17 |
| FF | EndOfStream | — | 1 |

23 opcodes, with unused values reserved. The raw bytecode is not a versioned transport protocol yet. `kehmra_execute` accepts a pointer plus explicit byte length.

## Default graphics state

Fill black enabled; stroke black disabled; width 1; nonzero fill; no viewport mapping (identity); empty path. A stream does not automatically clear the video target. Use `Clear` explicitly. `DrawLine` is stroke-only; enable stroke before calling. Rect/circle/ellipse/polyline/polygon and DrawPath use active fill/stroke. Polyline/open path fill is implicitly closed, while stroke stays open. Polygon and ClosePath close stroke edges. `SetPixel` and `Clear` are independent of fill/stroke and viewBox.

`BeginPath` discards previous path geometry. MoveTo starts a subpath. Subsequent segments use the current point; after ClosePath, a segment starts a new subpath at the closed subpath's start. `DrawPath` does not discard the path, allowing redraw with another paint. Geometry is transformed into device coordinates when appended; therefore changing viewBox with an existing path is rejected; call BeginPath first. Setting viewBox does not clear or move previously rendered pixels.

## SVG Loader v0.1

Supported: root svg with viewBox (or numeric width/height), groups, seven basic shape types, numeric or px lengths, direct/inherited fill/stroke properties, inline style for those properties, fill/stroke opacity, common named colors and #RGB/#RRGGBB/#RRGGBBAA, `none`, nonzero/evenodd. The default SVG stroke is butt/miter; since v0.1 implements round only, set `stroke-linecap="round"` and `stroke-linejoin="round"` explicitly wherever relevant. Fill-only shapes require neither. Root aspect ratio is centered meet. A viewBox is mandatory when width/height cannot be interpreted as simple lengths.

Path M/L/H/V/C/S/Q/T/A/Z commands support absolute/relative values, repeated parameter sets, reflected smooth controls; elliptical arcs are approximated as cubic segments no larger than 90° in the offline compiler (not a VM arc opcode). Arc flags must be separated numeric tokens; compact concatenated flag syntax is not supported. This is a deliberately constrained XML/geometry compiler; not a complete SVG standard validator. CSS, general transforms, rounded rects, gradients, text, filters, masks, clipping paths, nested svg, markers, and group opacity are out of scope. Use normalized inputs or extend the compiler deliberately. The original black logo needs none of those extensions.
