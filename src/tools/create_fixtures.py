#!/usr/bin/env python3
"""Independent bytecode fixtures; no import of the SVG compiler or C runtime.
Normal usage updates bytecode only. --initial-goldens explicitly creates missing
baselines from a supplied renderer (never overwrites an existing PPM).
"""
import argparse
import struct
import re
import subprocess
import xml.etree.ElementTree as ET
from pathlib import Path
ROOT=Path(__file__).resolve().parents[1]
FIX=ROOT/'test/fixtures'; REF=ROOT/'test/reference'
W=0xffffffff; B=0xff000000; R=0xffff0000; G=0xff00ff00; BLUE=0xff0000ff

def op(n,fmt='',*v):return bytes([n])+struct.pack('<'+fmt,*v)
def f(n,*v):return op(n,'f'*len(v),*v)
def u(n,v):return op(n,'I',v)
def flag(n,v):return op(n,'B',v)
def pts(n,*v):return u(n,len(v)//2)+struct.pack('<'+'f'*len(v),*v)
def stream(*v):return u(0,W)+b''.join(v)+op(255)
def draw_string(x,y,size,text):
    data=text.encode('utf-8')
    return op(0x35,'fffI',x,y,size,len(data))+data
def stroke(width=3,color=B):return flag(0x17,0)+flag(0x18,1)+u(0x11,color)+f(0x12,width)
def path(*v):return op(9)+b''.join(v)+op(8)
def box(x,y,w,h,reverse=False):
    p=[(x,y),(x+w,y),(x+w,y+h),(x,y+h)]
    if reverse:p=p[::-1]
    return f(10,*p[0])+b''.join(f(11,*q) for q in p[1:])+op(14)
# Numeric literals here are intentionally independent of the C enum.
CASES={
 'clear':(stream(u(0,0xff123456)),''),
 'pixel':(stream(op(1,'iiI',0,0,R),op(1,'iiI',63,63,BLUE),op(1,'iiI',32,32,G),op(1,'iiI',-1,2,B),op(1,'iiI',64,2,B)),''),
 'line':(stream(stroke(4),f(2,8,32,56,32)),'<line x1="8" y1="32" x2="56" y2="32" stroke="black" stroke-width="4" stroke-linecap="round"/>'),
 'line_diagonal':(stream(stroke(3),f(2,6,54,57,9)),'<line x1="6" y1="54" x2="57" y2="9" stroke="black" stroke-width="3" stroke-linecap="round"/>'),
 'rectangle':(stream(u(0x10,0xff2255aa),f(3,10,15,44,34)),'<rect x="10" y="15" width="44" height="34" fill="#2255aa"/>'),
 'circle':(stream(f(4,32,32,21)),'<circle cx="32" cy="32" r="21"/>'),
 'ellipse':(stream(f(5,32,32,25,14)),'<ellipse cx="32" cy="32" rx="25" ry="14"/>'),
 'polyline':(stream(stroke(3),pts(6,5,45,17,13,30,47,43,13,58,45)),'<polyline points="5,45 17,13 30,47 43,13 58,45" fill="none" stroke="black" stroke-width="3" stroke-linecap="round" stroke-linejoin="round"/>'),
 'polygon':(stream(pts(7,32,6,57,24,47,55,17,55,7,24)),'<polygon points="32,6 57,24 47,55 17,55 7,24"/>'),
 'concave':(stream(pts(7,4,4,60,4,60,60,32,32,4,60)),'<polygon points="4,4 60,4 60,60 32,32 4,60"/>'),
 'quadratic':(stream(stroke(3),path(f(10,6,52),f(12,32,-20,58,52))),'<path d="M6 52 Q32 -20 58 52" fill="none" stroke="black" stroke-width="3" stroke-linecap="round" stroke-linejoin="round"/>'),
 'cubic':(stream(stroke(3),path(f(10,6,49),f(13,14,-42,48,104,58,15))),'<path d="M6 49 C14 -42 48 104 58 15" fill="none" stroke="black" stroke-width="3" stroke-linecap="round" stroke-linejoin="round"/>'),
 'filled_path':(stream(path(f(10,32,5),f(13,56,4,66,44,32,58),f(13,-2,44,8,4,32,5),op(14))),'<path d="M32 5 C56 4 66 44 32 58 C-2 44 8 4 32 5 Z"/>'),
 'evenodd':(stream(flag(0x14,1),path(box(5,5,54,54),box(20,20,24,24))),'<path fill-rule="evenodd" d="M5 5 H59 V59 H5 Z M20 20 H44 V44 H20 Z"/>'),
 'nonzero':(stream(flag(0x14,0),path(box(5,5,54,54),box(20,20,24,24))),'<path fill-rule="nonzero" d="M5 5 H59 V59 H5 Z M20 20 H44 V44 H20 Z"/>'),
 'nonzero_hole':(stream(path(box(5,5,54,54),box(20,20,24,24,True))),'<path d="M5 5 H59 V59 H5 Z M20 44 H44 V20 H20 Z"/>'),
 'clipping':(stream(f(3,-10,-10,25,25),f(3,50,50,40,40),f(3,-30,20,10,10)),''),
 'viewbox':(stream(f(0x34,100,200,32,16),f(3,100,200,32,16),u(0x10,R),f(3,108,204,16,8)),''),
 'draw_string':(stream(u(0x10,0xff2255aa),draw_string(4,27,24,'AaO?'),
                       u(0x10,0xffa52f68),draw_string(4,54,29,'gyp')),''),
 'draw_string_viewbox':(stream(f(0x34,8,10,32,32),u(0x10,0x806017a6),
                               draw_string(5,22,15,'O?\nglyph')),''),
 'hello_world':(stream(u(0x10,0xff2255aa),draw_string(16,68,48,'Hello World!')),''),
 'end_only':(op(255),''),
 'sample_edges':(stream(u(0x10,R),path(box(10.5,4,10,8)),
                         u(0x10,G),path(box(10.500000953674316,16,10.000000953674316,8)),
                         u(0x10,BLUE),path(box(30.499998092651367,28,0.000003814697266,10)),
                         flag(0x14,1),path(box(30.5,42,10,10),
                                           box(35.499996185302734,42,0.000007629394532,10))), ''),
 'state':(stream(u(0x10,R),f(3,4,4,20,20),u(0x10,BLUE),flag(0x17,0),f(3,24,4,20,20),flag(0x17,1),f(3,40,4,20,20),flag(0x18,1),u(0x11,G),f(0x12,4),f(3,12,35,40,20)),''),
 'alpha':(stream(u(0x10,0x80ff0000),f(3,8,8,32,32),u(0x10,0x800000ff),f(3,24,24,32,32),u(0x10,0x00000000),f(3,0,0,64,64)),''),
 'open_fill':(stream(path(f(10,8,8),f(11,56,8),f(11,32,56))),'<path d="M8 8 L56 8 L32 56"/>'),
 'closed_stroke':(stream(stroke(4),path(f(10,8,8),f(11,56,8),f(11,32,56),op(14))),'<path d="M8 8 L56 8 L32 56 Z" fill="none" stroke="black" stroke-width="4" stroke-linecap="round" stroke-linejoin="round"/>'),
 'empty':(stream(op(9),op(8),f(4,32,32,0),f(3,3,3,0,5),pts(6)),''),
 'path_lifetime':(stream(op(9),f(10,4,4),f(11,24,4),f(11,24,24),op(14),u(0x10,R),op(8),u(0x10,BLUE),op(8),op(9),f(10,40,40),f(11,60,40),f(11,60,60),op(14),op(8)),''),
}
SIZES={'hello_world': (320,112), 'logo': (4096,4096)}

# Fixed v1.0 numeric ABI. Each instruction names a pixel-exact public VM test.
# Positive sizes count operands. Negative sizes count the fixed prefix, with
# further bytes from a little-endian length field at the end of that prefix.
OPCODE_GOLDENS={
    0x00: (4,'clear'), 0x01: (12,'pixel'), 0x02: (16,'line'),
    0x03: (16,'rectangle'), 0x04: (12,'circle'), 0x05: (16,'ellipse'),
    0x06: (-4,'polyline'), 0x07: (-4,'polygon'), 0x08: (0,'filled_path'),
    0x09: (0,'path_lifetime'), 0x0a: (8,'filled_path'), 0x0b: (8,'closed_stroke'),
    0x0c: (16,'quadratic'), 0x0d: (24,'cubic'), 0x0e: (0,'closed_stroke'),
    0x10: (4,'state'), 0x11: (4,'state'), 0x12: (4,'state'),
    0x14: (1,'evenodd'), 0x17: (1,'state'), 0x18: (1,'state'),
    0x34: (16,'viewbox'), 0x35: (-16,'hello_world'), 0xff: (0,'end_only'),
}

def fixture_opcodes(data):
    offset=0
    while offset<len(data):
        instruction=data[offset]
        operands,_=OPCODE_GOLDENS[instruction]
        offset+=1
        if operands<0:
            offset-=operands
            length=struct.unpack_from('<I',data,offset-4)[0]
            offset+=length*(1 if instruction==0x35 else 8)
        else:
            offset+=operands
        yield instruction
        if instruction==0xff and offset==len(data):
            return
        if instruction==0xff or offset>=len(data):
            break
    raise ValueError('invalid fixture length or END position')

def check_opcode_goldens():
    header = (ROOT / 'include/kehmra.h').read_text(encoding='utf-8').split('} kehmra_opcode;')[0]
    public = [int(value, 16) for value in re.findall(r'\bK_[A-Z_]+\s*=\s*0x([0-9a-fA-F]+)', header)]
    table = (ROOT / 'docs/bytecode.md').read_text(encoding='utf-8')
    documented = [int(value, 16) for value in re.findall(r'^\| `0x([0-9A-F]{2})` \|', table, re.MULTILINE)]
    fixed = sorted(OPCODE_GOLDENS)
    if sorted(public) != fixed or sorted(documented) != fixed:
        raise ValueError('Public opcode enum, bytecode reference, and pixel-exact fixtures disagree')
    for instruction,(_,name) in OPCODE_GOLDENS.items():
        data=(FIX/(name+'.bin')).read_bytes()
        if data!=CASES[name][0] or instruction not in set(fixture_opcodes(data)):
            raise ValueError(f'{name} does not match the fixed ABI for opcode {instruction:02X}')
        w,h=SIZES.get(name,(64,64))
        header=f'P6\n{w} {h}\n255\n'.encode('ascii')
        expected=(REF/(name+'.ppm')).read_bytes()
        if not expected.startswith(header) or len(expected)!=len(header)+w*h*3:
            raise ValueError(f'{name} has an invalid reference PPM')
    print(f'{len(OPCODE_GOLDENS)} fixed opcodes covered by pixel-exact fixtures.')

def logo():
    # Deliberately separate, tiny parser for the exact M/L/C/Z source asset only.
    root=ET.parse(ROOT/'assets/khemra_black.svg').getroot();s=u(0,W)+f(0x34,*map(float,root.attrib['viewBox'].split()))
    for el in root:
        a=el.attrib;s+=flag(0x17,1)+flag(0x18,0)+flag(0x14,a.get('fill-rule')=='evenodd')+u(0x10,B)
        if el.tag.endswith('circle'):s+=f(4,*[float(a[k]) for k in ('cx','cy','r')]);continue
        tokens=re.findall(r'[MLCZ]|-?\d+(?:\.\d+)?',a['d']);s+=op(9);i=0
        while i<len(tokens):
            c=tokens[i];i+=1;n={'M':2,'L':2,'C':6,'Z':0}[c];s+=f({'M':10,'L':11,'C':13,'Z':14}[c],*map(float,tokens[i:i+n]));i+=n
        s+=op(8)
    return s+op(255)

def independent(name):
    # Analytic colors for aligned primitives and known fractional coverage.
    rgb=bytearray(b'\xff'*64*64*3)
    def rect(x0,y0,x1,y1,c):
        for y in range(max(y0,0),min(y1,64)):
            for x in range(max(x0,0),min(x1,64)):
                i=3*(y*64+x);rgb[i:i+3]=bytes(c)
    black=(0,0,0);white=(255,255,255)
    if name=='clear':rect(0,0,64,64,(18,52,86))
    elif name=='pixel':rect(0,0,1,1,(255,0,0));rect(63,63,64,64,(0,0,255));rect(32,32,33,33,(0,255,0))
    elif name=='rectangle':rect(10,15,54,49,(34,85,170))
    elif name=='clipping':rect(0,0,15,15,black);rect(50,50,64,64,black)
    elif name=='viewbox':rect(0,16,64,48,black);rect(16,24,48,40,(255,0,0))
    elif name=='sample_edges':
        # Half-pixel sides cover 3 of 6 samples. The tiny strips between
        # sample centers cover none, even inside the even-odd contour.
        rect(11,4,20,12,(255,0,0));rect(10,4,11,12,(255,127,127));rect(20,4,21,12,(255,127,127))
        rect(11,16,20,24,(0,255,0));rect(10,16,11,24,(127,255,127));rect(20,16,21,24,(127,255,127))
        rect(31,42,40,52,(0,0,255));rect(30,42,31,52,(127,127,255));rect(40,42,41,52,(127,127,255))
    elif name in ('evenodd','nonzero','nonzero_hole'):
        rect(5,5,59,59,black)
        if name!='nonzero':rect(20,20,44,44,white)
    elif name=='alpha':
        rect(8,8,40,40,(255,127,127));rect(24,24,56,56,(127,127,255));rect(24,24,40,40,(127,63,191))
    elif name in ('empty','end_only'):pass
    else:return None
    return b'P6\n64 64\n255\n'+rgb

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--initial-goldens',type=Path);p.add_argument('--check-opcodes',action='store_true');args=p.parse_args()
    if args.check_opcodes:
        check_opcode_goldens()
        return
    FIX.mkdir(exist_ok=True);REF.mkdir(exist_ok=True)
    allcases={**CASES,'logo':(logo(),'')}
    for name,(data,svg) in allcases.items():
        (FIX/(name+'.bin')).write_bytes(data)
        if svg:(FIX/(name+'.svg')).write_text('<svg xmlns="http://www.w3.org/2000/svg" width="64" height="64" viewBox="0 0 64 64">'+svg+'</svg>\n',encoding='utf-8')
        dest=REF/(name+'.ppm')
        if args.initial_goldens and not dest.exists():
            expected=independent(name)
            if expected is not None:dest.write_bytes(expected)
            else:
                w,h=SIZES.get(name,(64,64))
                subprocess.run([str(args.initial_goldens.resolve()),str(FIX/(name+'.bin')),str(dest),str(w),str(h)],check=True)
    print(f'{len(allcases)} bytecode fixtures; 12 analytic oracle cases; remaining references require review.')
if __name__=='__main__':main()
