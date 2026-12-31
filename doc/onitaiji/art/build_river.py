"""村の裏手の清流。blender -b -P doc/onitaiji/art/build_river.py"""
import sys
from pathlib import Path
from math import sin, cos, pi

sys.path.insert(0, str(Path(__file__).resolve().parent))
from ground_paths import bank, river_road
from village_geometry import box, pole, rng, rock, save

# 水際までが歩ける一枚の地面。小石と草は当たり判定のない景観に分ける。
box('grass', 0, -.45, 11, 39, .9, 30)
save('River', 'Terrain')

def cedar(x, z, h, base=0):
    pole('cedar', (x, base, z), (x, base+h*.76, z), .36, .15)
    for j in range(3):
        pole('pine' if j < 2 else 'leaf', (x, base+h*(.16+.2*j), z),
             (x, base+h*(.58+.21*j), z), h*(.24-.045*j), .03, 8)

# 谷の両岸と、重なって見える遠くの尾根。
box('pine', 0, -1.1, -37, 140, 1.5, 42)
box('moss', 0, -1.1, 37, 140, 1.5, 82)
for i in range(30):
    a=i*pi/15
    rock('mist' if i%2 else 'haze', 59*cos(a), -6, 59*sin(a), 24, rng.uniform(19,37), 22, 2)
for i in range(65):
    x=rng.uniform(-44,44)
    z=rng.uniform(-37,-22)
    rock('leaf', x, -.8, z, 6, rng.uniform(3,7), 6, 2)
    cedar(x, z, rng.uniform(6,17), 1)
for side in [-1,1]:
    for j in range(16):
        z=j*2.1-3
        x=side*rng.uniform(18,22)
        rock('pine', x, -.7, z, 3, 3.6, 3, 2)
        cedar(x, z, rng.uniform(7,14))
for j in range(20):
    cedar(j*2.4-23, rng.uniform(26,30), rng.uniform(8,14))

# 水深に沿って色を変え、対岸の苔むした岩の間に細い滝を落とす。
box('water', 0, -.6, -10, 90, .7, 14)
box('deep', 0, -.285, -11, 90, .1, 7)
box('shallow', 0, -.28, -5, 90, .13, 3.2)
for j in range(47):
    x=j*1.7-39
    if -10 < x < -3:
        continue
    z=rng.uniform(-18,-16)
    h=rng.uniform(1.6,4.2)
    rock('slate', x, -.4, z, 3, h, 2.6, 2)
    rock('moss', x, h*.64, z, 2.5, h*.32, 2, 2)
# 水の落ち口を岩で挟み、滝壺に細かい飛沫を散らす。
rock('slate', -6.55, 1.25, -16.66, 3.6, 2.55, 2.34, 2)
for x in [-9.16,-3.9]:
    rock('stone',x,1.2,-14.85,1.43,2.96,1.48,2)
    rock('moss',x,3.5,-14.85,1.25,.76,1.37,2)
for j in range(9):
    x=-8+j*.38
    height=3.3+.27*sin(j*2.1)
    tone=['water','shallow','foam','shallow'][j%4]
    box(tone,x,height*.5-.11,-14.1,.41,height+.18,.25,.22)
    rock(tone,x,height-.13,-14.77,.35,.23,.58,2)
    for i in range(4):
        rock('foam',x+rng.uniform(-.42,.42),rng.uniform(.02,.42),rng.uniform(-13.7,-13.1),.07,.08,.07)
    rock('foam', x, -.13, -13.65, .68, .35, .58, 2)
for x,z,r in [(-12,-9,1.8),(-9,-10,.8),(5,-12,1.2),(9,-9,2.3),(13,-7,.9),(2,-7,.66),(-19,-8,2)]:
    rock('shallow', x, -.22, z, 2.1*r, .035, r*1.35, 2)
    rock('foam', x-.24*r, -.2, z, 1.3*r, .08, r, 2)
    rock('slate', x, -.32, z, r, r*.72, r, 2)

# 手前は砂利の河原から細い土の道へ。
x,z,w,d = bank
box('gravel', x, -.013, z, w, .045, d)
for x in range(-19,20):
    rock('gravel', x, .003, .75, 1.65, .014, rng.uniform(.6,2), 2)
    rock('granite', x, -.19, -4, 1.27, .26, rng.uniform(.53,1.3), 2)
for x,z,w,d in river_road:
    rock('path', x, .003, z, w, .022, d, 2)
for i in range(270):
    x,z=rng.uniform(-18,18),rng.uniform(-3.95,1.1)
    r=rng.uniform(.055,.23)
    rock(rng.choice(['stone','granite','sand']), x, .015, z, r, r*.33, r*.82)
for i in range(110):
    x=rng.choice([-1,1])*rng.uniform(4,17)
    z=rng.uniform(-3.6,21)
    if 0<z<2:
        continue
    for j in range(4):
        dx=rng.uniform(-.36,.36)
        h=rng.uniform(.32,.9)
        pole('leaf' if j%2 else 'lime', (x,0,z), (x+dx,h,z+.1), .068,.007,4)
        if j==0 and z<0:
            pole('wheat', (x+dx,h,z+.1), (x+dx*1.44,h+.29,z+.13), .052,.01,5)
# 枝垂れた川柳と、川面に近い根元の石。
for x,z in [(9.6,-16.3),(-16,-16.5)]:
    pole('cedar',(x,0,z),(x-1.1,5.9,z+1),.54,.25)
    for j in range(6):
        a=j*pi/3
        u,v=x-1.1+2.2*cos(a),z+1+1.9*sin(a)
        pole('cedar',(x-.7,3.65,z+.62),(u,6.3,v),.24,.07)
        rock('leaf',u,6.4,v,2.27,1.56,2.17,2)
        for k in range(6):
            t=k*pi/3
            px,pz=u+1.53*cos(t),v+1.45*sin(t)
            pole('lime' if k%2 else 'leaf',(px,6.45,pz),
                 (px-.23,rng.uniform(2.22,4.35),pz),.36,.024,5)
save('RiverView')

# 12m ごとに同じ流紋を置き、折り返しを画面の外に隠す。
for j in range(34):
    x,z=rng.uniform(0,12),rng.uniform(-14.5,-4.8)
    length=rng.uniform(.36,2.3)
    width=rng.uniform(.036,.12)
    for i in range(-5,5):
        box('foam' if j%4==0 else 'shallow', x+i*12, -.164, z, length, .012, width)
save('RiverCurrent')
