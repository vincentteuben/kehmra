#!/usr/bin/env python3
"""Optional independent visual review (requires cairosvg, Pillow, numpy, scipy).
Never writes or replaces the engine's exact golden PPMs. The independent oracle
is checked in; regular tests do not require any of these packages.
"""
from pathlib import Path
import argparse, io, json
import cairosvg
from PIL import Image
import numpy as np
from scipy.ndimage import binary_dilation,binary_erosion
ROOT=Path(__file__).resolve().parents[1]

def main():
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--write-missing-logo-oracle',action='store_true');args=p.parse_args()
    results=[]
    for svg in sorted((ROOT/'test/fixtures').glob('*.svg'))+[ROOT/'assets/khemra_black.svg']:
        logo=svg.parent.name=='assets';n=4096 if logo else 64;name='logo' if logo else svg.stem
        actual=np.array(Image.open(ROOT/f'test/reference/{name}.ppm').convert('RGB'))
        expected=np.array(Image.open(io.BytesIO(cairosvg.svg2png(url=str(svg),output_width=n,output_height=n,background_color='white'))).convert('RGB'))
        if name=='rectangle':
            results.append({'name':name,'pixels':n*n,'different_rgb_pixels':int(np.any(actual!=expected,axis=2).sum())});continue
        a=actual[:,:,0]<128;b=expected[:,:,0]<128
        diff=a!=b;union=np.count_nonzero(a|b);intersection=np.count_nonzero(a&b)
        near=binary_dilation(b,iterations=3)^binary_erosion(b,iterations=3)
        results.append({'name':name,'pixels':n*n,'different_binary_pixels':int(diff.sum()),'intersection_over_union':float(intersection/union),'outside_3_pixel_boundary':int(np.count_nonzero(diff&~near))})
        if logo and args.write_missing_logo_oracle:
            out=ROOT/'test/reference/independent/logo_cairo.ppm'
            if not out.exists():
                mono=np.where(b,0,255).astype(np.uint8)
                with out.open('wb') as f:f.write(f'P6\n{n} {n}\n255\n'.encode());f.write(np.repeat(mono[:,:,None],3,axis=2).tobytes())
    print(json.dumps(results,indent=2))
if __name__=='__main__':main()
