"""帰村の食卓。blender -b -P doc/onitaiji/art/build_village_supper.py"""
from math import cos, sin, pi
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from village_geometry import bm, colors, pole, rock, save


def disk(color, x, y, z, radius, height, top=None):
    pole(color, (x, y, z), (x, y + height, z), radius, top, 32)


def bowl(x, z, size, large=False):
    # 高台、漆の胴、縁、内側を連続した断面で作る。大椀の縁には一か所欠けがある。
    profile = [(.12, 0), (.12, .055), (.19, .08), (.26, .16), (.30, .28),
               (.30, .30), (.27, .30), (.25, .19), (.16, .11)]
    rings = []
    for j, (radius, height) in enumerate(profile):
        ring = []
        for i in range(32):
            a = i * pi / 16
            chip = .085 if large and i == 26 and j in (4, 5, 6) else 0
            ring.append(bm.verts.new((x + size * radius * cos(a), z + size * radius * sin(a),
                                      size * (height - chip))))
        rings.append(ring)
    for j, (low, high) in enumerate(zip(rings, rings[1:])):
        color = ('gold' if j in (1, 4, 5) else 'blue') if large else ('gold' if j == 5 else 'persimmon')
        for i in range(32):
            face = bm.faces.new((low[i-1], low[i], high[i], high[i-1]))
            face.material_index = list(colors).index(color)
    bm.faces.new(rings[0][::-1]).material_index = list(colors).index('cedar')
    bm.faces.new(rings[-1]).material_index = list(colors).index('cedar')
    rock('paper', x, .26*size, z, .26*size, .13*size, .26*size, 2)
    for i in range(8):
        rock('paper', x+.14*size*cos(i), .35*size, z+.14*size*sin(i), .071*size, .047*size, .06*size)
    rock('persimmon', x, .404*size, z, .072*size, .052*size, .072*size, 2)


# 卓面を高さゼロとして、食器の位置を合わせる。
for x in (-1.42, 1.42):
    for z in (-1.42, 1.42):
        disk('cedar', x, -1.05, z, .16, .93, .21)
disk('cedar', 0, -.2, 0, 2.75, .15)
disk('oak', 0, -.05, 0, 2.76, .05)
for i in range(8):
    a = i * pi / 4
    x, z = sin(a), cos(a)
    # GLB の前後どちらから配置しても、空席は別モデルで指定できるよう両端を除く。
    if i not in (0, 4):
        bowl(2.04*x, 2.04*z, 1)
    for r in (2.44, 2.51):
        pole('cedar', (r*x-.44*z, .022, r*z+.44*x), (r*x+.44*z, .022, r*z-.44*x), .023, .013)
for x in (-.88, .88):
    disk('blue', x, 0, 0, .54, .08, .62)
    for j in range(6):
        rock(('lime', 'gold', 'persimmon')[j%3], x+.31*cos(j*pi/3), .14, .31*sin(j*pi/3), .17, .105, .16, 2)
disk('cedar', 0, 0, 0, .39, .37, .43)
disk('straw', 0, .37, 0, .46, .055)
disk('beam', 0, .425, 0, .10, .08)
save('SupperTable')
bowl(0, 0, 1)
save('RiceBowl')
bowl(0, 0, 1.68, True)
save('RasetsumaruBowl')
