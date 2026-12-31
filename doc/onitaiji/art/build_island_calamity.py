"""封印の底から浮かぶ災い。blender -b -P doc/onitaiji/art/build_island_calamity.py"""
import sys
from math import sin, cos, pi
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from village_geometry import pole, rock, save, rng, materials

# 墨色の煙、紫の火、面の奥で燃える目。
for name, color in [('charcoal','211628'), ('blue','502456'), ('pink','bb285a')]:
    mat = next(m for m in materials if m.name == name)
    mat.diffuse_color = tuple((v/255)**2.2 for v in bytes.fromhex(color)) + (1,)
    mat.node_tree.nodes.get('Principled BSDF').inputs['Base Color'].default_value = mat.diffuse_color

# 島の底へ続く渦。外縁に逆巻く炎と岩片を散らす。
for i in range(12):
    a = i*pi/6
    for j in range(7):
        b = a+j*.23
        r = .8+j*.42
        rock('blue' if (i+j)%4 == 0 else 'charcoal',r*cos(b),j*1.25,r*sin(b),1.7,2,1.6,2)
    x,z = 4*cos(a),4*sin(a)
    pole('blue',(x,5,z),(x*1.6,10+rng.random()*3,z*1.4),1.15,0)
    for j in range(3):
        rock('pink' if j==0 else 'slate',x*1.7,rng.uniform(3,11),z*1.7,.23,.48,.25)

# 肩から突き出す二本の腕と、地面をつかむ鉤爪。
for side in (-1,1):
    def point(x,y,z):
        return side*x,y,z
    rock('charcoal',*point(4,9,0),3,2.6,2.6,2)
    pole('charcoal',point(4,9,0),point(7,6,1),2,1.35)
    pole('blue',point(7,6,1),point(6,6,4),1.4,1.8)
    rock('charcoal',*point(6,6,4),2,1.6,1.5,2)
    for i in range(4):
        x = 4.65+i*.9
        pole('charcoal',point(x,6,4),point(x,6.6,6),.64,.45)
        pole('granite',point(x,6.6,6),point(x-.25,4.7,6.8),.46,0)

# 割れた白い面に三つの眼。額の紋は桃の三粒を逆さにした形。
rock('charcoal',0,11,1,4.35,4,3.6,3)
for side in (-1,1):
    pole('blue',point(2,12,1),point(4.7,14,1),1.55,.85)
    pole('gold',point(4.7,14,1),point(5,17.6,1.6),.86,0)
    pole('granite',point(1.05,8.1,3.85),point(2,13.5,3.45),.3,1.9,6)
    pole('charcoal',point(.38,10.55,4.65),point(3.1,12,4.72),.38,.7)
    pole('pink',point(.5,10.6,5.05),point(2.85,11.85,5.22),.12,.38)
    rock('gold',*point(1.8,11.28,5.57),.21,.4,.17,2)
    pole('paper',point(1.85,9.6,4.52),point(1.4,7.65,4.8),.38,0)
    rock('gold',*point(.42,13.74,4.12),.23,.31,.18,2)
rock('pink',0,12.42,4.52,.6,1,.36,2)
rock('gold',0,12.42,4.86,.19,.63,.13,2)
save('IslandCalamity')
