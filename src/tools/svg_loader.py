#!/usr/bin/env python3
"""Compile a subset of SVG to KEHMRA v1.0 bytecode. Python stdlib only."""
import argparse
import math
import re
import struct
import sys
import xml.etree.ElementTree as ET
from pathlib import Path

NUM = r'[+-]?(?:\d*\.\d+|\d+\.?\d*)(?:[eE][+-]?\d+)?'
TOK = re.compile(NUM + r'|[A-Za-z]')
BLACK=0xff000000
WHITE=0xffffffff
IDENTITY=(1.,0.,0.,1.,0.,0.)
XML_SPACE = '{http://www.w3.org/XML/1998/namespace}space'
DRAW_STRING = 0x35

def compose(left,right):
    a,b,c,d,e,f=left;A,B,C,D,E,F=right
    return (a*A+c*B,b*A+d*B,a*C+c*D,b*C+d*D,a*E+c*F+e,b*E+d*F+f)

def transform(s):
    """SVG translate and similarity matrices, composed in SVG list order."""
    result=IDENTITY;end=0
    for match in re.finditer(r'([A-Za-z]+)\s*\(([^()]*)\)',s):
        if s[end:match.start()].strip(' ,\t\r\n'):raise ValueError('invalid transform list')
        name=match[1];p=numbers(match[2]);end=match.end()
        if name=='translate' and len(p) in (1,2):m=(1,0,0,1,p[0],p[1] if len(p)==2 else 0)
        elif name=='matrix' and len(p)==6:m=tuple(p)
        else:raise ValueError('only translate and similarity matrix transforms supported')
        a,b,c,d,_,_=m;scale=a*a+b*b
        if not all(math.isfinite(v) for v in m) or scale<=0 or not math.isclose(scale,c*c+d*d,rel_tol=1e-9) or not math.isclose(a*c+b*d,0.,abs_tol=1e-9*scale):
            raise ValueError('non-uniform or skew matrix unsupported')
        result=compose(result,m)
    if s[end:].strip(' ,\t\r\n'):raise ValueError('invalid transform list')
    return result

def point(m,x,y):
    a,b,c,d,e,f=m
    return a*x+c*y+e,b*x+d*y+f

class TransformedPath:
    def __init__(self,stream,matrix):self.stream,self.matrix=stream,matrix
    def op(self,*args):self.stream.op(*args)
    def f(self,op,*args):
        self.stream.f(op,*(v for i in range(0,len(args),2) for v in point(self.matrix,args[i],args[i+1])))

class Stream:
    def __init__(self): self.data=bytearray()
    def op(self, op, fmt='', *args):
        self.data += bytes([op])+struct.pack('<'+fmt,*args)
    def f(self,op,*args): self.op(op,'f'*len(args),*args)
    def color(self,op,c): self.op(op,'I',c)
    def flag(self,op,b): self.op(op,'B',int(b))
    def points(self,op,pts):
        self.op(op,'I',len(pts)); self.data += struct.pack('<'+'ff'*len(pts),*(n for p in pts for n in p))
    def text(self, x, baseline_y, size, text):
        encoded = text.encode('utf-8')
        self.op(DRAW_STRING, 'fffI', x, baseline_y, size, len(encoded))
        self.data += encoded

def numbers(s):
    values=re.findall(NUM,s)
    if re.sub(NUM,'',s).strip(' ,\t\r\n'): raise ValueError('invalid numeric list: '+s)
    return [float(v) for v in values]
def length(s):
    s=s.strip()
    if s.endswith('px'): s=s[:-2]
    if not re.fullmatch(NUM,s): raise ValueError('unsupported length '+s)
    return float(s)
def paint(s):
    s=s.strip().lower()
    if s=='none': return None
    named={'black':0,'white':0xffffff,'red':0xff0000,'green':0x008000,'blue':0xff,'yellow':0xffff00,'gray':0x808080,'grey':0x808080,'transparent':0}
    if s=='transparent':return 0
    if s in named:return 0xff000000|named[s]
    if re.fullmatch(r'#[0-9a-f]{3}',s):s='#'+''.join(c*2 for c in s[1:])
    if re.fullmatch(r'#[0-9a-f]{6}',s):return 0xff000000|int(s[1:],16)
    if re.fullmatch(r'#[0-9a-f]{8}',s):return (int(s[-2:],16)<<24)|int(s[1:7],16)
    raise ValueError('unsupported paint '+s)
def opacity(c,s):
    a=float(s)
    if not 0<=a<=1:raise ValueError('opacity out of range')
    return (round((c>>24)*a)<<24)|(c&0xffffff)

def draw_text(st, element, style, declarations, matrix):
    if len(element):
        raise ValueError('only plain text content is supported in <text>')
    if any(key in declarations for key in ('dx', 'dy', 'rotate', 'textLength', 'lengthAdjust')):
        raise ValueError('per-glyph positioning and textLength are unsupported')
    if style['text-anchor'] != 'start' or style['font-style'] != 'normal' or style['font-weight'] != 'normal':
        raise ValueError('text supports start anchoring and normal font style/weight')
    if paint(style['stroke']) is not None:
        raise ValueError('text strokes are unsupported')
    a, b, c, d, _, _ = matrix
    if a <= 0 or a != d or b != 0 or c != 0:
        raise ValueError('text supports only translation and positive uniform scaling')
    x, y = point(matrix, length(element.get('x', '0')), length(element.get('y', '0')))
    size = a * length(style['font-size'])
    if not (abs(x) <= 1e8 and abs(y) <= 1e8 and 0 < size <= 1e8):
        raise ValueError('invalid text baseline or font size')

    text = re.sub(r'[\t\r\n]', ' ', element.text or '')
    if style[XML_SPACE] != 'preserve':
        text = re.sub(r' +', ' ', text.strip(' '))
    fill = paint(style['fill'])
    if text and fill is not None:
        st.flag(0x17, True)
        st.color(0x10, opacity(fill, style['fill-opacity']))
        st.text(x, y, size, text)

def arc(st,x,y,rx,ry,angle,large,sweep,X,Y):
    if large not in (0,1) or sweep not in (0,1):raise ValueError('invalid arc flags')
    if (x,y)==(X,Y):return
    rx,ry=abs(rx),abs(ry)
    if not rx or not ry:st.f(0x0b,X,Y);return
    phi=math.radians(angle%360);co,si=math.cos(phi),math.sin(phi)
    dx,dy=(x-X)/2,(y-Y)/2;u,v=co*dx+si*dy,-si*dx+co*dy
    lam=u*u/(rx*rx)+v*v/(ry*ry)
    if lam>1:rx*=math.sqrt(lam);ry*=math.sqrt(lam)
    den=(rx*v)**2+(ry*u)**2
    k=(1 if large!=sweep else -1)*math.sqrt(max(0,(rx*ry)**2/den-1))
    cu,cv=k*rx*v/ry,-k*ry*u/rx
    cx,cy=co*cu-si*cv+(x+X)/2,si*cu+co*cv+(y+Y)/2
    a=math.atan2((v-cv)/ry,(u-cu)/rx)
    b=math.atan2((-v-cv)/ry,(-u-cu)/rx)
    delta=(b-a)%(2*math.pi)
    if not sweep:delta-=2*math.pi
    n=max(1,math.ceil(abs(delta)/(math.pi/2)))
    def pt(t):return (cx+co*rx*math.cos(t)-si*ry*math.sin(t),cy+si*rx*math.cos(t)+co*ry*math.sin(t))
    def derivative(t):return (-co*rx*math.sin(t)-si*ry*math.cos(t),-si*rx*math.sin(t)+co*ry*math.cos(t))
    for i in range(n):
        t=a+delta*i/n;z=a+delta*(i+1)/n;h=4/3*math.tan((z-t)/4)
        p,q=pt(t),pt(z);d,e=derivative(t),derivative(z)
        st.f(0x0d,p[0]+h*d[0],p[1]+h*d[1],q[0]-h*e[0],q[1]-h*e[1],*( (X,Y) if i==n-1 else q))

def path(st,d):
    t=TOK.findall(d)
    if TOK.sub('',d).strip(' ,\t\r\n'):raise ValueError('invalid path syntax')
    i=0;cmd=None;prev='';x=y=sx=sy=0.;last=None;started=False
    sizes={'M':2,'L':2,'H':1,'V':1,'Q':4,'T':2,'C':6,'S':4,'A':7}
    st.op(0x09)
    while i<len(t):
        if t[i].isalpha():cmd=t[i];i+=1
        if not cmd:raise ValueError('missing path command')
        c=cmd.upper();rel=cmd.islower()
        if not started and c!='M':raise ValueError('path must begin with M')
        if c=='Z':st.op(0x0e);x,y=sx,sy;prev=c;cmd=None;continue
        if c not in sizes:raise ValueError('unsupported path command '+cmd)
        n=sizes[c]
        if i+n>len(t) or any(v.isalpha() for v in t[i:i+n]):raise ValueError('incomplete path command '+cmd)
        p=list(map(float,t[i:i+n]));i+=n
        def xy(j):return (p[j]+(x if rel else 0),p[j+1]+(y if rel else 0))
        if c=='M':x,y=xy(0);sx,sy=x,y;st.f(0x0a,x,y);cmd='l' if rel else 'L';started=True
        elif c=='L':x,y=xy(0);st.f(0x0b,x,y)
        elif c=='H':x=p[0]+(x if rel else 0);st.f(0x0b,x,y)
        elif c=='V':y=p[0]+(y if rel else 0);st.f(0x0b,x,y)
        elif c=='Q':q=xy(0);x,y=xy(2);st.f(0x0c,*q,x,y);last=q
        elif c=='T':q=(2*x-last[0],2*y-last[1]) if prev in ('Q','T') else (x,y);x,y=xy(0);st.f(0x0c,*q,x,y);last=q
        elif c=='C':q,r=xy(0),xy(2);x,y=xy(4);st.f(0x0d,*q,*r,x,y);last=r
        elif c=='S':q=(2*x-last[0],2*y-last[1]) if prev in ('C','S') else (x,y);r=xy(0);x,y=xy(2);st.f(0x0d,*q,*r,x,y);last=r
        elif c=='A':X,Y=xy(5);arc(st,x,y,*p[:5],X,Y);x,y=X,Y
        prev=c
    st.op(0x08)

def compile_svg(source, background=WHITE):
    root=ET.parse(source).getroot()
    if root.tag.split('}')[-1]!='svg':raise ValueError('root must be svg')
    vb=numbers(root.attrib['viewBox']) if 'viewBox' in root.attrib else [0,0,length(root.attrib['width']),length(root.attrib['height'])]
    if len(vb)!=4 or min(vb[2:])<=0:raise ValueError('invalid viewBox')
    st=Stream();st.color(0,background);st.f(0x34,*vb)
    props={'fill':'black','stroke':'none','stroke-width':'1','fill-rule':'nonzero','fill-opacity':'1','stroke-opacity':'1','stroke-linecap':'butt','stroke-linejoin':'miter'}
    props.update({'font-size': '16', 'font-style': 'normal', 'font-weight': 'normal',
                  'text-anchor': 'start', XML_SPACE: 'default'})
    def walk(el, inherited,root_node=False,matrix=IDENTITY):
        tag=el.tag.split('}')[-1];a=el.attrib
        if el.tag.startswith('{') and not el.tag.startswith('{http://www.w3.org/2000/svg}'):return
        if tag in ('title','desc','metadata'):return
        if tag=='defs' and not len(el):return
        if tag not in ('svg','g','line','rect','circle','ellipse','polyline','polygon','path','text'):raise ValueError('unsupported element '+tag)
        if tag=='svg' and not root_node:raise ValueError('nested svg unsupported')
        style=dict(inherited)
        declarations=dict(a)
        for entry in a.get('style','').split(';'):
            if entry.strip():
                k,v=entry.split(':',1);declarations[k.strip()]=v.strip()
                if k.strip()=='transform':raise ValueError('CSS transforms unsupported')
        matrix=compose(matrix,transform(a.get('transform','')))
        if 'transform' in declarations and 'transform' not in a:raise ValueError('CSS transforms unsupported')
        # These stroke-only settings have no visual effect when stroke is none.
        if declarations.get('stroke',inherited['stroke'])=='none':
            for key in ('stroke-dasharray','stroke-dashoffset','paint-order'):declarations.pop(key,None)
        if any(k in declarations for k in ('clip-path','mask','filter','stroke-dasharray','stroke-dashoffset','class','vector-effect','marker-start','marker-mid','marker-end','paint-order','mix-blend-mode','shape-rendering')):raise ValueError('unsupported SVG styling on '+tag)
        if declarations.get('opacity','1')!='1':raise ValueError('group/element opacity unsupported; use fill-opacity/stroke-opacity')
        if declarations.get('display')=='none' or declarations.get('visibility')=='hidden':return
        if root_node and a.get('preserveAspectRatio','xMidYMid meet') not in ('xMidYMid meet','xMidYMid'):raise ValueError('only xMidYMid meet supported')
        for k in props:
            if k in declarations:style[k]=declarations[k]
        if tag in ('svg','g'):
            for child in el:walk(child,style,matrix=matrix)
            return
        if tag == 'text':
            draw_text(st, el, style, declarations, matrix)
            return
        transformed=matrix!=IDENTITY
        if transformed and tag not in ('path','circle'):raise ValueError('transforms supported only on paths and circles')
        fill,stroke=paint(style['fill']),paint(style['stroke'])
        st.flag(0x17,fill is not None);st.flag(0x18,stroke is not None)
        if style['fill-rule'] not in ('evenodd','nonzero'):raise ValueError('unsupported fill rule')
        st.flag(0x14,style['fill-rule']=='evenodd')
        if fill is not None:st.color(0x10,opacity(fill,style['fill-opacity']))
        if stroke is not None:
            if (tag not in ('rect','circle','ellipse','polygon') and style['stroke-linecap']!='round') or (tag not in ('line','circle','ellipse') and style['stroke-linejoin']!='round'):raise ValueError('only round stroke caps/joins supported; specify them explicitly')
            st.color(0x11,opacity(stroke,style['stroke-opacity']));st.f(0x12,length(style['stroke-width'])*math.hypot(matrix[0],matrix[1]))
        def f(k,default='0'):return length(a.get(k,default))
        if tag=='line':st.f(2,f('x1'),f('y1'),f('x2'),f('y2'))
        elif tag=='rect':
            x,y,w,h=f('x'),f('y'),f('width'),f('height')
            if 'rx' in a or 'ry' in a:raise ValueError('rounded rect unsupported; use path')
            st.f(3,x,y,w,h)
        elif tag=='circle':st.f(4,*point(matrix,f('cx'),f('cy')),f('r')*math.hypot(matrix[0],matrix[1]))
        elif tag=='ellipse':st.f(5,f('cx'),f('cy'),f('rx'),f('ry'))
        elif tag in ('polyline','polygon'):
            p=numbers(a.get('points',''))
            if len(p)%2:raise ValueError('odd points list')
            st.points(6 if tag=='polyline' else 7,list(zip(p[::2],p[1::2])))
        elif tag=='path':path(TransformedPath(st,matrix) if transformed else st,a.get('d',''))
    walk(root,props,True);st.op(0xff);return bytes(st.data)

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('input',type=Path);p.add_argument('output',type=Path);args=p.parse_args()
    try:
        data=compile_svg(args.input);args.output.write_bytes(data);print(f'{args.output}: {len(data)} bytes')
    except (ValueError,KeyError,OverflowError,ZeroDivisionError,struct.error,ET.ParseError,OSError) as exc:print(f'SVG loader: {exc}',file=sys.stderr);return 1
    return 0
if __name__=='__main__':sys.exit(main())
