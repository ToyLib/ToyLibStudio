"""災いの胸から分離した核。blender -b -P doc/onitaiji/art/build_calamity_core.py"""
import sys
from pathlib import Path
from math import sin, cos, pi

sys.path.insert(0, str(Path(__file__).resolve().parent))
from village_geometry import materials, pole, rock, save

red = next(m for m in materials if m.name == 'pink')
red.diffuse_color = (1, .026, .008, 1)
red.node_tree.nodes.get('Principled BSDF').inputs['Base Color'].default_value = red.diffuse_color
rock('pink',0,0,0,.65,.74,.65,3)
for side in (-1,1):
    rock('paper',0,0,.59*side,.13,.38,.1,2)
# 金の縁に三つの欠けを残す。
for i in range(30):
    if i%10 == 0:
        continue
    def rim(j):
        a = j*pi/15
        return .83*cos(a),.83*sin(a),0
    pole('gold',rim(i),rim(i+1),.06)
save('CalamityCore')
