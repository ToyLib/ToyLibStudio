"""記憶の桃で浮かぶ三つ渦の印。blender -b -P doc/onitaiji/art/build_shadow_seal.py"""
from math import cos, sin, pi
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from village_geometry import bm, colors, save


def stroke(angle, turn, radius, width, count):
    # 清流の桃と同じ三つ渦を、氷色の縁取りと墨の二層で地面に描く。
    for layer, color in enumerate(('foam', 'charcoal')):
        for i in range(count + 1):
            t = i/count
            a = angle + turn*t
            r = radius(t)
            w = width(t)/2 + (.005 if layer == 0 else 0)
            pair = [bm.verts.new((5*d*cos(a), 5*d*sin(a), layer*.012)) for d in (r-w, r+w)]
            if i:
                bm.faces.new((last[0], last[1], pair[1], pair[0])).material_index = list(colors).index(color)
            last = pair


for i in range(3):
    a = pi/2 + i*2*pi/3
    stroke(a, 1.98, lambda t: .261-.034*t, lambda t: .009+.054*(1-t), 44)
    stroke(a+.23, 2.81, lambda t: .052+.17*t, lambda t: .005+.093*sin(t*pi)**1.3, 54)
    stroke(a-.03, .29, lambda t: .264+.112*t, lambda t: .002+.061*(1-t), 16)
save('ShadowSeal')
