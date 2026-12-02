"""Assemble the render benchmark's text, vector logos and panel geometry."""

import io
from pathlib import Path
import sys
import xml.etree.ElementTree as ET

Import("env")

project = Path(env.subst("$PROJECT_DIR"))
sys.path.insert(0, str(project / "tools"))
sys.dont_write_bytecode = True
from svg_loader import Stream, compile_svg, numbers
from create_fixtures import OPCODE_GOLDENS, fixture_opcodes


PANEL_W, PANEL_H = 780, 620
PANELS = (
    (0, 0, "01 / VECTOR TYPE", "Color", "Letters in motion", "Curve / fill / clip",
     "khemra_black.svg", 0xDCE7FF, 0x334FC3, 0xED6F99),
    (1, 0, "02 / LOGO STUDY", "Crown", "Black, gold & red", "A study in outlines",
     "crown.svg", 0xFFE2CC, 0x942940, 0xDC7946),
    (2, 0, "03 / ZOOM", "Focus", "Far to near", "Follow the contours",
     "prometheus1_logo.svg", 0xDDF3DE, 0x185A56, 0x56A87D),
    (2, 1, "04 / GLYPHS", "Type", "Aa Bb Cc 123", "Sphinx of black quartz",
     "khemra_black.svg", 0xF5DFFC, 0x62388C, 0xA968CC),
    (1, 1, "05 / GEOMETRY", "Form", "Paths and circles", "Edges under magnification",
     "crown.svg", 0xF8EDBC, 0x744318, 0xBC863B),
    (0, 1, "06 / PAN", "Drift", "View in motion", "Every frame is vector",
     "prometheus1_logo.svg", 0xCCEDF5, 0x215784, 0x5093C6),
)


def fill(stream, color):
    stream.color(0x10, 0xFF000000 | color)


def text(stream, x, baseline, size, color, value):
    data = value.encode("ascii")
    fill(stream, color)
    stream.op(0x35, "fffI", x, baseline, size, len(data))
    stream.data.extend(data)


def logo(stream, name, x, y, side):
    asset = ET.parse(project.parent / "design" / name).getroot()
    left, top, width, height = numbers(asset.attrib["viewBox"])
    scale = side / max(width, height)
    dx = x + (side - width * scale) / 2 - left * scale
    dy = y + (side - height * scale) / 2 - top * scale
    root = ET.Element("svg", {"viewBox": "0 0 1 1"})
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
    col, row, kicker, headline, line, caption, mark, light, dark, accent = data
    x, y = col * 830, row * 670
    stream = Stream()
    stream.flag(0x17, True)
    stream.flag(0x18, False)
    stream.flag(0x14, False)
    fill(stream, light)
    stream.f(0x03, x, y, PANEL_W, PANEL_H)
    fill(stream, accent)
    stream.f(0x03, x, y, PANEL_W, 13)
    text(stream, x + 47, y + 93, 34, dark, kicker)
    text(stream, x + 40, y + 249, 183, dark, headline)
    fill(stream, accent)
    stream.f(0x03, x + 49, y + 285, PANEL_W - 98, 3)
    text(stream, x + 45, y + 394, 53, dark, line)
    text(stream, x + 45, y + 458, 31, dark, caption)
    for i, color in enumerate((dark, accent, 0xFFFFFF)):
        fill(stream, color)
        stream.f(0x04, x + 65 + i * 47, y + 539, 13)
    logo(stream, mark, x + 511, y + 327, 225)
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
