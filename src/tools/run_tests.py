#!/usr/bin/env python3
"""Compile and execute the same C test suite without PlatformIO (GCC or Clang).
Also performs the loader integration checks; only Python standard library needed.
"""
from pathlib import Path
import argparse, os, shlex, struct, subprocess, sys, tempfile
import svg_loader
from create_fixtures import check_opcode_goldens
ROOT=Path(__file__).resolve().parents[1]

def run(cmd):
    print('+',subprocess.list2cmdline([str(x) for x in cmd]),flush=True)
    subprocess.run([str(x) for x in cmd],cwd=ROOT,check=True)

def svg_text_checks(renderer, folder):
    source = folder / 'hello_world.svg'
    source.write_text('''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 320 112">
      <g transform="translate(16 8)" fill="#2255aa" font-size="24px">
        <text transform="matrix(2 0 0 2 0 0)" x="0" y="30">  Hello\n  World! </text>
      </g>
    </svg>''', encoding='utf-8')
    data = svg_loader.compile_svg(source)
    expected = (bytes.fromhex('00 ff ff ff ff 34') + struct.pack('<4f', 0, 0, 320, 112)
                + bytes.fromhex('17 01 10 aa 55 22 ff 35')
                + struct.pack('<3fI', 16, 68, 48, 12) + b'Hello World!\xff')
    assert data == expected, 'SVG text must emit the exact DrawString v1.0 wire format'
    code = folder / 'hello_world.bin'
    output = folder / 'hello_world.ppm'
    code.write_bytes(data)
    run([renderer, code, output, 320, 112])
    assert output.read_bytes() == (ROOT / 'test/reference/hello_world.ppm').read_bytes(), 'SVG text pixel mismatch'

    source.write_text('''<svg width="64" height="64" xml:space="preserve">
      <g fill="red" fill-opacity="0.5">
        <text fill="none">invisible</text><text> A\t&amp;\n\u00e9 </text>
      </g>
    </svg>''', encoding='utf-8')
    text = ' A & \u00e9 '.encode('utf-8')
    expected = (bytes.fromhex('00 ff ff ff ff 34') + struct.pack('<4f', 0, 0, 64, 64)
                + bytes.fromhex('17 01 10 00 00 ff 80 35')
                + struct.pack('<3fI', 0, 0, 16, len(text)) + text + b'\xff')
    assert svg_loader.compile_svg(source) == expected, 'SVG text whitespace, paint, or UTF-8 byte count'

def loader_checks(renderer):
    def compare_output(source,ref,folder):
        data=svg_loader.compile_svg(source);code=folder/(source.stem+'.bin');out=folder/(source.stem+'.ppm');code.write_bytes(data)
        dim='4096' if source.parent.name=='assets' else '64'
        run([renderer,code,out,dim,dim]);assert out.read_bytes()==ref.read_bytes(),f'{source.name}: pixel mismatch'
        return data
    with tempfile.TemporaryDirectory(prefix='kehmra-') as name:
        d=Path(name)
        data=compare_output(ROOT/'assets/khemra_black.svg',ROOT/'test/reference/logo.ppm',d)
        assert data==(ROOT/'test/fixtures/logo.bin').read_bytes(),'loader vs independent logo bytecode'
        count=1
        for source in sorted((ROOT/'test/fixtures').glob('*.svg')):
            compare_output(source,ROOT/f'test/reference/{source.stem}.ppm',d);count+=1
        svg_text_checks(renderer, d)
        count += 1
        # All ten path command families, relative forms, inherited styling, and arcs.
        paths=[('M8 8 L56 8 L56 56 L8 56 Z','m8 8 h48 v48 h-48 z'),
               ('M8 32 Q20 4 32 32 Q44 60 56 32','M8 32 q12 -28 24 0 t24 0'),
               ('M8 32 C16 8 24 8 32 32 C40 56 48 56 56 32','M8 32 c8 -24 16 -24 24 0 s16 24 24 0')]
        for left,right in paths:
            s1=svg_loader.Stream();s2=svg_loader.Stream();svg_loader.path(s1,left);svg_loader.path(s2,right);assert s1.data==s2.data,(left,right)
        s=svg_loader.Stream();svg_loader.path(s,'M8 32 A24 24 0 0 1 56 32 a24 24 0 0 1 -48 0 Z')
        assert s.data.count(bytes([0x0d]))>=4 # at least four cubic instructions (byte count is a lower-bound sanity check)
        # SVG arc end-to-end: compare its center and extents; no internal VM calls.
        arcsvg=d/'arc.svg';arcsvg.write_text('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64"><g fill="#f00"><path d="M8 32 A24 24 0 0 1 56 32 a24 24 0 0 1 -48 0 Z"/></g></svg>')
        code=d/'arc.bin';out=d/'arc.ppm';code.write_bytes(svg_loader.compile_svg(arcsvg));run([renderer,code,out,64,64]);rgb=out.read_bytes().split(b'\n',3)[3]
        def px(x,y):return rgb[3*(64*y+x):3*(64*y+x)+3]
        assert px(32,32)==b'\xff\0\0' and px(7,32)==b'\xff\xff\xff' and px(32,8)==b'\xff\0\0' and px(32,56)==b'\xff\xff\xff'
        # Nested transforms must match independently specified final coordinates.
        transformed=d/'transformed.svg';plain=d/'plain.svg'
        transformed.write_text('<svg viewBox="0 0 64 64"><defs/><g transform="translate(8 4)"><g transform="matrix(0 2 -2 0 32 0)"><path d="M0 0 L8 0 L0 8 Z"/><circle cx="8" cy="8" r="2"/></g></g></svg>')
        plain.write_text('<svg viewBox="0 0 64 64"><path d="M40 4 L40 20 L24 4 Z"/><circle cx="24" cy="20" r="4"/></svg>')
        assert svg_loader.compile_svg(transformed)==svg_loader.compile_svg(plain),'nested SVG transform composition'
        crown=svg_loader.compile_svg(ROOT.parent/'design/crown.svg')
        assert crown==(ROOT/'assets/crown.bin').read_bytes(),'committed crown bytecode is stale'
        code=d/'crown.bin';out=d/'crown.ppm';code.write_bytes(crown)
        run([renderer,code,out,1280,720])
        image=out.read_bytes();assert image.startswith(b'P6\n1280 720\n255\n') and len(image)==len(b'P6\n1280 720\n255\n')+1280*720*3
        assert len(set(image.split(b'\n',3)[3]))>2,'crown must include colored jewels'
        for fragment in ('<text><tspan>unsupported</tspan></text>',
                         '<text text-anchor="middle">centered</text>',
                         '<text font-size="0">zero size</text>',
                         '<text x="1 2">per-glyph positions</text>',
                         '<text transform="matrix(0 1 -1 0 0 0)">rotated</text>',
                         '<text stroke="red">outlined</text>',
                         '<rect width="10" height="10" transform="rotate(5)"/>','<path d="M 1"/>','<path d="L 1 2"/>','<path d="M0 0 L10 10" stroke="black" stroke-linecap="square" transform="translate(1)"/>','<circle r="2" transform="matrix(2 0 0 3 0 0)"/>','<path d="M0 0L1 1" style="transform:translate(1)"/>'):
            p=d/'invalid.svg';p.write_text('<svg width="64" height="64">'+fragment+'</svg>')
            try:svg_loader.compile_svg(p)
            except (ValueError,KeyError):pass
            else:raise AssertionError('unsupported SVG accepted: '+fragment)
    print(f'Loader: {count} exact SVG/PPM comparisons, logo bytecode equality, relative/smooth/arc and rejection checks passed.')

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--cc',default=os.environ.get('CC','gcc'));p.add_argument('--sanitize',action='store_true');p.add_argument('--skip-loader',action='store_true');args=p.parse_args()
    build=ROOT/'build';build.mkdir(exist_ok=True);ext='.exe' if os.name=='nt' else '';exe=build/('kehmra'+ext);test=build/('test_vm'+ext)
    flags=['-std=c99','-Wall','-Wextra','-Werror','-ffp-contract=off','-O2','-Iinclude']
    if os.name=='nt':flags+=['-D__USE_MINGW_ANSI_STDIO=1']
    if args.sanitize:flags+=['-O1','-g','-fno-omit-frame-pointer','-fsanitize=address,undefined']
    cc=shlex.split(args.cc,posix=os.name!='nt')
    for source,dest in [('src/main.c',exe),('test/test_vm/test_vm.c',test)]:run([*cc,*flags,source,'-lm','-o',dest])
    run([test]);
    check_opcode_goldens()
    if not args.skip_loader:loader_checks(exe)
if __name__=='__main__':
    try:main()
    except (subprocess.CalledProcessError,AssertionError,OSError) as exc:print(f'FAIL: {exc}',file=sys.stderr);sys.exit(1)
