"""Embed the checked-in crown bytecode in the Tab5 firmware."""

from pathlib import Path
from struct import unpack_from

Import("env")


def crown_commands(data):
    """Yield the opcode, payload offset and point count for each command."""
    # Each entry gives the payload size in bytes and the number of leading XY pairs.
    commands = {
        0x00: (4, 0),   # Clear
        0x04: (12, 1),  # Circle
        0x08: (0, 0),   # DrawPath
        0x09: (0, 0),   # BeginPath
        0x0A: (8, 1),   # MoveTo
        0x0B: (8, 1),   # LineTo
        0x0C: (16, 2),  # QuadraticTo
        0x0D: (24, 3),  # CubicTo
        0x0E: (0, 0),   # ClosePath
        0x10: (4, 0),   # FillColor
        0x11: (4, 0),   # StrokeColor
        0x12: (4, 0),   # StrokeWidth
        0x14: (1, 0),   # FillRule
        0x17: (1, 0),   # FillEnabled
        0x18: (1, 0),   # StrokeEnabled
        0x34: (16, 0),  # ViewBox
    }

    offset = 0
    while offset < len(data):
        opcode = data[offset]
        if opcode == 0xFF and offset == len(data) - 1:
            return
        if opcode not in commands:
            raise ValueError(f"Unsupported crown opcode {opcode:#04x} at byte {offset}")
        payload_size, point_count = commands[opcode]
        payload = offset + 1
        offset = payload + payload_size
        if offset > len(data):
            raise ValueError(f"Truncated crown command at byte {payload - 1}")
        yield opcode, payload, point_count

    raise ValueError("Missing End opcode in crown bytecode")


asset = Path(env.subst("$PROJECT_DIR")) / "assets" / "crown.bin"
build_dir = Path(env.subst("$BUILD_DIR"))
header = build_dir / "crown_bytecode.h"
data = asset.read_bytes()
rows = [
    "    " + ", ".join(f"0x{value:02x}" for value in data[offset:offset + 12]) + ","
    for offset in range(0, len(data), 12)
]
content = "static const uint8_t crown_bytecode[] = {\n" + "\n".join(rows) + "\n};\n"
commands = list(crown_commands(data))
offsets = ", ".join(
    str(payload + 8 * point)
    for _, payload, point_count in commands
    for point in range(point_count)
)
viewbox_offset, = (payload for opcode, payload, _ in commands if opcode == 0x34)
point_bounds = []
for opcode, payload, point_count in commands:
    for point in range(point_count):
        x, y = unpack_from("<ff", data, payload + 8 * point)
        radius = unpack_from("<f", data, payload + 8)[0] if opcode == 0x04 else 0
        point_bounds.extend(((x - radius, y - radius), (x + radius, y + radius)))
# A Bézier stays inside the bounds of its control points and endpoints.
xs, ys = zip(*point_bounds)
bounds = ", ".join(f"{value:.9e}f" for value in (min(xs), min(ys), max(xs), max(ys)))
content += f"static const size_t crown_point_offsets[] = {{{offsets}}};\n"
content += f"static const size_t crown_viewbox_offset = {viewbox_offset};\n"
content += f"static const float crown_bounds[] = {{{bounds}}};\n"
build_dir.mkdir(parents=True, exist_ok=True)
if not header.exists() or header.read_text(encoding="ascii") != content:
    header.write_text(content, encoding="ascii")
env.Append(CPPPATH=[str(build_dir)])
