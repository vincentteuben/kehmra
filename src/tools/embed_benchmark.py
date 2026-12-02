"""Assemble the render benchmark's text, vector logos and panel geometry."""

import io
from pathlib import Path
import sys
import xml.etree.ElementTree as ET

Import("env")

project = Path(env.subst("$PROJECT_DIR"))
sys.path.insert(0, str(project / "tools"))
sys.dont_write_bytecode = True
from svg_loader import Stream, compile_svg, numbers, paint
from create_fixtures import OPCODE_GOLDENS, fixture_opcodes


PANEL_W, PANEL_H = 780, 620
PANELS = (
    (0, 0, "VECTOR TYPE", "Color", "Letters in motion", "Curve / fill / clip",
     "khemra_black.svg", 0x18234B, 0xA6B7FF, 0xF5A0DA),
    (1, 0, "LOGO STUDY", "Crown", "Warm metal tones", "A study in outlines",
     "crown.svg", 0x392136, 0xFFAD99, 0xFFD497),
    (2, 0, "ZOOM", "Focus", "Far to near", "Follow the contours",
     "prometheus1_logo.svg", 0x132F2D, 0x94F5CE, 0xD4EE7F),
    (2, 1, "GLYPHS", "Type", "Aa Bb Cc 123", "Sphinx of black quartz",
     "khemra_black.svg", 0x2F204B, 0xEAAAFB, 0xB4C0FF),
    (1, 1, "GEOMETRY", "Form", "Paths and circles", "Edges in close-up",
     "crown.svg", 0x38271F, 0xFFD27C, 0xFF9A67),
    (0, 1, "PAN", "Drift", "View in motion", "A continuous camera path",
     "prometheus1_logo.svg", 0x102F43, 0x89E5F8, 0x8CF0DC),
)


def fill(stream, color):
    stream.color(0x10, 0xFF000000 | color)


def mix(base, accent, amount):
    channels = [round(((base >> shift) & 255) * (1 - amount) + ((accent >> shift) & 255) * amount)
                for shift in (16, 8, 0)]
    return channels[0] << 16 | channels[1] << 8 | channels[2]


def rounded_rect(stream, x, y, w, h, r, color):
    fill(stream, color)
    stream.op(0x09)
    stream.f(0x0A, x + r, y)
    stream.f(0x0B, x + w - r, y)
    stream.f(0x0C, x + w, y, x + w, y + r)
    stream.f(0x0B, x + w, y + h - r)
    stream.f(0x0C, x + w, y + h, x + w - r, y + h)
    stream.f(0x0B, x + r, y + h)
    stream.f(0x0C, x, y + h, x, y + h - r)
    stream.f(0x0B, x, y + r)
    stream.f(0x0C, x, y, x + r, y)
    stream.op(0x0E)
    stream.op(0x08)


def text(stream, x, baseline, size, color, value):
    data = value.encode("ascii")
    fill(stream, color)
    stream.op(0x35, "fffI", x, baseline, size, len(data))
    stream.data.extend(data)


def tint_paints(asset, palette, default, detail):
    def tint(value, fallback):
        source = paint(value)
        if source is None or source >> 24 == 0:
            return value
        rgb = palette.get(source & 0xFFFFFF, fallback)
        alpha = source >> 24
        return f"#{rgb:06x}" if alpha == 255 else f"#{rgb:06x}{alpha:02x}"

    for element in asset.iter():
        fallback = detail if element.tag.endswith("}circle") else default
        for key in ("fill", "stroke"):
            if key in element.attrib:
                element.set(key, tint(element.get(key), fallback))
        if "style" in element.attrib:
            declarations = []
            for entry in element.get("style").split(";"):
                key, sep, value = entry.partition(":")
                if sep and key.strip() in ("fill", "stroke"):
                    entry = f"{key}:{tint(value, fallback)}"
                declarations.append(entry)
            element.set("style", ";".join(declarations))


def logo(stream, name, x, y, side, base, primary, secondary):
    asset = ET.parse(project.parent / "design" / name).getroot()
    if name == "crown.svg":
        # Keep the outline and jewel shapes distinct in the new palette.
        outline = mix(base, primary, .52)
        palette = {0x000000: outline, 0x931616: secondary, 0x996329: primary,
                   0x388522: mix(secondary, 0xFFFFFF, .46)}
        tint_paints(asset, palette, primary, secondary)
    else:
        tint_paints(asset, {}, primary, secondary)
    left, top, width, height = numbers(asset.attrib["viewBox"])
    scale = side / max(width, height)
    dx = x + (side - width * scale) / 2 - left * scale
    dy = y + (side - height * scale) / 2 - top * scale
    root = ET.Element("svg", {"viewBox": "0 0 1 1", "fill": f"#{primary:06x}"})
    style = {key: value for key, value in asset.attrib.items() if key in ("style", "fill", "stroke", "fill-rule")}
    group = ET.SubElement(root, "g", {
        **style, "transform": f"matrix({scale:.9f} 0 0 {scale:.9f} {dx:.9f} {dy:.9f})"
    })
    group.extend(asset)
    program = compile_svg(io.BytesIO(ET.tostring(root)))
    # Omit the SVG program's Clear, ViewBox and End instructions. The
    # benchmark provides one shared camera and background for the scene.
    prefix_size = 5 + 17
    assert program[0] == 0x00 and program[5] == 0x34 and program[-1] == 0xFF
    stream.data.extend(program[prefix_size:-1])


def panel(data):
    col, row, kicker, headline, line, caption, mark, base, primary, secondary = data
    x, y = col * 830, row * 670
    stream = Stream()
    stream.flag(0x17, True)
    stream.flag(0x18, False)
    stream.flag(0x14, False)
    edge = mix(base, primary, .37)
    rounded_rect(stream, x, y, PANEL_W, PANEL_H, 36, edge)
    rounded_rect(stream, x + 2, y + 2, PANEL_W - 4, PANEL_H - 4, 34, base)

    # The angled field stays inside the card's rounded corners.
    fill(stream, mix(base, primary, .085))
    stream.points(0x07, [(x + u, y + v) for u, v in
                         ((558, 12), (743, 12), (766, 36), (766, 537), (704, 571), (399, 571))])

    rounded_rect(stream, x + 48, y + 47, 228, 48, 24, mix(base, primary, .20))
    text(stream, x + 66, y + 81, 26, primary, kicker)
    text(stream, x + 45, y + 251, 174, mix(primary, 0xFFFFFF, .52), headline)
    rounded_rect(stream, x + 48, y + 302, 106, 6, 3, secondary)
    fill(stream, edge)
    stream.f(0x03, x + 166, y + 304, 181, 2)
    text(stream, x + 48, y + 367, 40, primary, line)
    text(stream, x + 48, y + 418, 30, mix(base, primary, .74), caption)

    center_x, center_y = x + 600, y + 378
    for radius, color in ((145, edge), (143, mix(base, primary, .12)),
                          (125, mix(base, primary, .29)), (123, mix(base, primary, .19))):
        fill(stream, color)
        stream.f(0x04, center_x, center_y, radius)
    fill(stream, secondary)
    stream.f(0x04, center_x + 102, center_y - 102, 5)
    stream.f(0x04, center_x - 102, center_y + 102, 5)
    logo(stream, mark, center_x - 104, center_y - 104, 208, base, primary, secondary)

    for i, color in enumerate((primary, secondary, edge)):
        rounded_rect(stream, x + 48 + i * 54, y + 535, 42, 9, 4.5, color)
    fill(stream, edge)
    stream.f(0x03, x + 48, y + 570, 684, 2)
    return x, y, stream.data


prefix = Stream()
prefix.color(0x00, 0xFF0D1528)
prefix.f(0x34, 0, 0, 1, 1)


def opcode_stress():
    stream = Stream()
    stream.color(0x00, 0xFF0D1528)
    stream.f(0x34, 0, 0, 1280, 512)
    stream.op(0x01, "iiI", 3, 3, 0xFFFFFFFF)
    for row in range(3):
        for col in range(4):
            x, y = 16 + 315 * col, 16 + 163 * row
            stream.flag(0x17, True)
            stream.flag(0x18, False)
            fill(stream, 0x253659)
            stream.f(0x03, x, y, 296, 146)
            fill(stream, 0x58CFD3)
            stream.f(0x04, x + 24, y + 32, 14)
            stream.f(0x05, x + 66, y + 32, 19, 11)
            stream.op(0x07, "Iffffff", 3, x + 91, y + 43, x + 110, y + 16, x + 130, y + 43)
            stream.flag(0x18, True)
            stream.color(0x11, 0xFFFFB871)
            stream.f(0x12, 3)
            stream.f(0x02, x + 145, y + 18, x + 165, y + 43)
            stream.flag(0x17, False)
            stream.op(0x06, "Iffffffff", 4, x + 178, y + 42, x + 193, y + 17, x + 207, y + 41, x + 220, y + 30)
            stream.flag(0x17, True)
            stream.flag(0x14, (row + col) % 2)
            stream.op(0x09)
            stream.f(0x0A, x + 231, y + 43)
            stream.f(0x0B, x + 235, y + 22)
            stream.f(0x0C, x + 260, y + 1, x + 273, y + 22)
            stream.f(0x0D, x + 302, y + 34, x + 270, y + 51, x + 248, y + 36)
            stream.op(0x0E)
            stream.op(0x08)
            text(stream, x + 12, y + 87, 30, 0xF5DFFC, "Hello World!")
            text(stream, x + 12, y + 125, 19, 0xDBE9FF, "0123456789 / QqWw")
    stream.op(0xFF)
    if set(fixture_opcodes(stream.data)) != OPCODE_GOLDENS.keys():
        raise ValueError("Stress workload must exercise every v1.0 opcode")
    return stream.data


compiled = [panel(spec) for spec in PANELS]
lines = ["// Generated by tools/embed_benchmark.py.", "#pragma once", ""]
for name, data in [("prefix", prefix.data), ("stress", opcode_stress())] + [(f"panel_{i}", p[2]) for i, p in enumerate(compiled)]:
    if name == "stress":
        lines.append("#ifdef KEHMRA_PROFILE")
    lines.append(f"static const uint8_t benchmark_{name}[] = {{")
    for i in range(0, len(data), 16):
        lines.append("    " + ", ".join(f"0x{value:02x}" for value in data[i:i + 16]) + ",")
    lines.extend(["};", ""])
    if name == "stress":
        lines.extend(["#endif", ""])
lines.append("static const Panel benchmark_panels[] = {")
for i, (x, y, _) in enumerate(compiled):
    lines.append(f"    {{{x}, {y}, {PANEL_W}, {PANEL_H}, benchmark_panel_{i}, sizeof(benchmark_panel_{i})}},")
lines.append("};")
lines.append("")
build_dir = Path(env.subst("$BUILD_DIR"))
build_dir.mkdir(parents=True, exist_ok=True)
header = build_dir / "benchmark_scene.h"
content = "\n".join(lines)
if not header.exists() or header.read_text(encoding="ascii") != content:
    header.write_text(content, encoding="ascii")
env.Append(CPPPATH=[str(build_dir)])
