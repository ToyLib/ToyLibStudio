"""黒潮の浜。blender -b -P doc/onitaiji/art/build_coast.py"""
from math import cos, sin, pi
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from village_geometry import box, pole, rock, rng, save, colors, materials

# 他のステージと独立した、墨に藍と紫を混ぜた海の色。
for key, rgb in dict(deep='17172e', water='292745', shallow='514769', mist='9188aa',
                     sand='e0b685', pink='9444c2', petal='e295ff', persimmon='c64323').items():
    mat = materials[list(colors).index(key)]
    mat.diffuse_color = tuple((v/255)**2.2 for v in bytes.fromhex(rgb)) + (1,)
    mat.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = mat.diffuse_color

box('sand', 0, -.65, 11, 60, 1.3, 30)
save('Coast', 'Terrain')

# 遠景の鬼ヶ島。双角の峰と、村から見えていた光柱。
box('deep', 0, -1, -47, 174, 1.5, 88)
box('water', 0, -.62, -9, 95, .81, 11)
box('shallow', 0, -.5, -5, 76, .63, 2.5)
for i in range(15):
    x = i * 2 - 11
    rock('blue', x, -2, -51 + rng.uniform(-3, 3), 5, 4 + 6*sin(i*pi/15), 5, 2)
for side in (-1, 1):
    x = 3 + side * 4
    pole('charcoal', (x, 3, -48), (x+side*2, 12, -48), 4, 1.5, 7)
    pole('charcoal', (x+side*2, 12, -48), (x+side*3, 17, -48), 1.5, .03, 7)
    pole('pink', (3+side*1.6, 1, -49), (3+side*1.6, 66, -49), .28)
    pole('petal', (3+side*2.1, 1, -49), (3+side*2.1, 66, -49), .075)
pole('charcoal', (3, 0, -49), (3, 66, -49), 1.45)
for i in range(255):
    z = rng.uniform(-42, -6)
    box(rng.choice(['shallow', 'blue', 'mist']), rng.uniform(-48, 48), -.18, z,
        rng.uniform(.4, 4), .026, rng.uniform(.04, .15))

# 風に傾いた浜松と岬の岩肌。砂浜の中央は戦闘用に空ける。
def pine(x, y, z, sign):
    top = (x + sign*1.4, y+4, z)
    pole('cedar', (x, y, z), top, .38, .19)
    for j in range(5):
        end = (top[0]+2*cos(2.5*j), y+4.2+.42*j, z+1.6*sin(2.5*j))
        pole('cedar', (x+sign, y+3, z), end, .15, .07)
        rock('pine', *end, 2.2, .93, 2, 2)
        rock('leaf', end[0], end[1]+.54, end[2], 1.76, .68, 1.7, 2)

for side in (-1, 1):
    for j in range(23):
        z = j*2.5-23
        x = side*rng.uniform(23, 26)
        h = rng.uniform(2, 7) if z < 1 else rng.uniform(4, 11)
        rock('slate', x, -.8, z, 5, h, 5, 2)
        rock('charcoal', x+side*6, 0, z, 7, h*1.5, 6, 2)
        if j % 3 == 0:
            pine(x, h-.9, z, -side)
    for j in range(9):
        x = side*(6+j*2)
        rock('slate', x, 0, 27, 4, rng.uniform(4, 8), 5, 2)
        if j % 2:
            pine(x, 4, 27, -side)
    for j in range(13):
        rock('charcoal', side*rng.uniform(14, 22), -.3, rng.uniform(-19,-5), 2, rng.uniform(.6,3), 2)
box('path', 0, -.56, 36, 90, 1, 24)
for i in range(18):
    rock('haze', i*4-34, 0, 45, 8, rng.uniform(9,20), 9, 2)

# 沖の夫婦岩にしめ縄と紙垂を渡す。
for x,h in [(10,6.2),(15,4.2)]:
    rock('slate', x, 0, -14, 2.2, h, 2.6, 2)
    pole('cedar', (x,h-1,-14), (x,h+.8,-14), .14)
for i in range(10):
    def knot(t):
        return (10+5*t, 6.5-2*t-.8*sin(t*pi), -14)
    a, b = knot(i/10), knot((i+1)/10)
    pole('straw', a, b, .09)
    if i % 2:
        box('paper', a[0], a[1]-.23, -14, .18, .44, .06)
        box('paper', a[0]+.1, a[1]-.56, -14, .18, .38, .06)
# 舟をつなぐ古い桟橋と目印の朱の幟。
for i in range(15):
    box('beam' if i%3 else 'oak', -10, .05, -3.8-i*.53, 2.7, .19, .49)
for x in (-11.25,-8.75):
    for z in (-4,-7.5,-11):
        pole('cedar', (x,-1,z), (x,1,z), .17)
        pole('straw', (x,.61,z), (x,.82,z), .19)
pole('bark', (-11,0,-4), (-11,5.8,-4), .1)
box('persimmon', -11.58,4,-4,1.04,3,.07)
rock('paper', -11.58,4.5,-3.94,.36,.36,.055,2)
for i in range(390):
    x,z = rng.uniform(-19,19),rng.uniform(-3.8,22)
    r = rng.uniform(.04,.22)
    rock(rng.choice(['dust','gravel','path']), x, 0, z, r, r*.14, r*.6)
    if abs(x)>16 and i%2:
        for j in range(6):
            pole('wheat', (x,0,z), (x+rng.uniform(-.5,.5),rng.uniform(.3,.9),z+.26),.045,.01,4)
# 満潮時の砂の筋と流木。低い起伏だけにして足元の見通しを保つ。
for j in range(5):
    for i in range(73):
        x = i*.55-20
        z = -2.8+j*.42+.4*sin(x*.54)+.16*cos(x*1.41)
        if rng.random() > .35:
            box('dust' if j%2 else 'gravel',x,.009+j*.002,z,.56,.012,rng.uniform(.07,.25))
for x,z in [(-14,5),(13,12),(-8,19),(7,1.2)]:
    pole('bark',(x-1.5,.11,z+.4),(x+1.3,.14,z-.4),.16,.1)
    pole('beam',(x,.13,z),(x+.55,.38,z+.35),.09,.035)
    for i in range(9):
        rock('stone' if i%2 else 'gravel',x+rng.uniform(-2,2),.02,z+rng.uniform(-.75,.75),.22,.11,.17)
save('CoastView')

# 和船。船首と船尾を反らし、横木と櫂を積む。
for i in range(-6,7):
    t = abs(i)/7
    w = 1.42*(1-t*t)
    z = i*.57
    box('beam',0,.15+.72*t**3,z,w*2,.38,.62)
    for side in (-1,1):
        box('cedar',side*w,.49+.72*t**3,z,.19,.82,.63)
        box('oak',side*w,.92+.72*t**3,z,.24,.12,.66)
    if i in (-3,0,3):
        box('oak',0,.75,z,w*2,.16,.44)
pole('cedar',(0,.6,-3.3),(0,2,-4.3),.22,.13)
pole('straw',(-1.65,1.2,-2),(1.72,1.13,2.5),.08)
box('oak',1.7,1.14,2.55,.36,.09,.84)
save('CoastBoat')

# 波頭は別メッシュにし、岸に沿ったうねりを保って前後に動かす。
for row in range(4):
    for i in range(156):
        x = i*.37-29
        z = -4.65-row*2.7+.22*sin(x+row)+.1*cos(3*x)
        if rng.random() > .09+.17*row:
            box('foam' if row==0 else 'mist',x,-.11,z,.4,.045,rng.uniform(.09,.36))
save('CoastSurf')
