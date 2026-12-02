#!/usr/bin/env python3
"""Build KEHMRA and render the original crown at 1280x720. No image libraries needed."""
import argparse
import os
from pathlib import Path
import shutil
import struct
import subprocess
import sys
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


def build_renderer(build, compiler):
    windows = os.name == 'nt'
    env = 'windows_cli' if windows else 'native'
    extension = '.exe' if windows else ''
    pio = shutil.which('pio') or shutil.which('platformio')
    if not pio:
        penv = Path.home() / '.platformio/penv'
        candidate = penv / ('Scripts/platformio.exe' if windows else 'bin/platformio')
        if candidate.is_file():
            pio = str(candidate)
    if pio and compiler is None:
        try:
            subprocess.run([pio, 'run', '-e', env], cwd=ROOT, check=True)
        except (OSError, subprocess.CalledProcessError) as exc:
            print(f'PlatformIO build failed ({exc}); trying system GCC.', file=sys.stderr)
        else:
            return ROOT / '.pio/build' / env / ('program' + extension)

    compiler = compiler or shutil.which('gcc')
    if not compiler:
        raise OSError('Install PlatformIO or put GCC on PATH. Use --cc to specify an installed GCC.')
    renderer = build / ('crown_renderer' + extension)
    flags = ['-std=c99', '-O2', '-ffp-contract=off', '-Iinclude']
    if windows:
        flags.append('-D__USE_MINGW_ANSI_STDIO=1')
    subprocess.run([compiler, *flags, 'src/main.c', '-lm', '-o', str(renderer)], cwd=ROOT, check=True)
    return renderer


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--open', action='store_true', help='Open the PNG in the Windows image viewer')
    parser.add_argument('--cc', metavar='GCC', help='Use this GCC executable directly, without PlatformIO')
    args = parser.parse_args()
    build = ROOT / 'build'
    build.mkdir(exist_ok=True)
    try:
        renderer = build_renderer(build, args.cc)
    except (OSError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f'Could not build the crown renderer: {exc}\n')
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
