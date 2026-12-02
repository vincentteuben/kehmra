#!/usr/bin/env python3
"""Build KEHMRA and render the original crown at 1280x720. No image libraries needed."""
import argparse
import os
from pathlib import Path
import shutil
import struct
import subprocess
import zlib

import svg_loader

ROOT = Path(__file__).resolve().parents[1]


def ppm_to_png(source, output):
    magic, dimensions, maximum, rgb = source.read_bytes().split(b'\n', 3)
    width, height = map(int, dimensions.split())
    if magic != b'P6' or maximum != b'255' or len(rgb) != width * height * 3:
        raise ValueError('Expected KEHMRA RGB888 P6 output')

    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data))

    rows = b''.join(b'\0' + rgb[i:i + width * 3] for i in range(0, len(rgb), width * 3))
    output.write_bytes(b'\x89PNG\r\n\x1a\n'
                       + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 2, 0, 0, 0))
                       + chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b''))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--open', action='store_true', help='Open the PNG in the Windows image viewer')
    args = parser.parse_args()
    env = 'windows_x86' if os.name == 'nt' else 'native'
    pio = shutil.which('pio') or shutil.which('platformio')
    if not pio:
        penv = Path.home() / '.platformio/penv'
        candidate = penv / ('Scripts/platformio.exe' if os.name == 'nt' else 'bin/platformio')
        if candidate.is_file():
            pio = str(candidate)
    if not pio:
        parser.error('PlatformIO not found. Run this from the PlatformIO terminal in VS Code.')
    # pio test uses the same program path; always rebuild the CLI before rendering.
    subprocess.run([pio, 'run', '-e', env], cwd=ROOT, check=True)
    renderer = ROOT / '.pio/build' / env / ('program.exe' if os.name == 'nt' else 'program')
    build = ROOT / 'build'
    build.mkdir(exist_ok=True)
    binary, ppm, png = (build / ('crown.' + ext) for ext in ('bin', 'ppm', 'png'))
    binary.write_bytes(svg_loader.compile_svg(ROOT.parent / 'design/crown.svg'))
    subprocess.run([str(renderer), str(binary), str(ppm), '1280', '720'], cwd=ROOT, check=True)
    ppm_to_png(ppm, png)
    print(f'Created {png} (1280 x 720)')
    if args.open:
        if os.name == 'nt':
            os.startfile(png)
        else:
            print('Open the PNG in your image viewer.')


if __name__ == '__main__':
    main()
