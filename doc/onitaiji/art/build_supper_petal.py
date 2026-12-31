"""羅刹丸の席に落ちる一枚の桜。blender -b -P doc/onitaiji/art/build_supper_petal.py"""
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from village_geometry import bm, colors, save

# 先の切れ込みと、中央から縁へ向かう反り。回転中に裏面も見えるよう厚みを持たせる。
outline = [(0, -.156), (.067, -.084), (.101, -.012), (.099, .064),
           (.067, .119), (.025, .137), (0, .089), (-.028, .132),
           (-.076, .111), (-.101, .05), (-.095, -.033), (-.055, -.098)]
rings = []
for y in (.009, .003):
    rings.append([bm.verts.new((x, z, y + 2.5*x*x + .65*z*z)) for x, z in outline])
top, bottom = rings
for i in range(len(top)):
    bm.faces.new((bottom[i-1], bottom[i], top[i], top[i-1])).material_index = list(colors).index('pink')
for ring, height, reverse in [(top, .009, False), (bottom, .003, True)]:
    center = bm.verts.new((0, -.012, height))
    for i in range(len(ring)):
        face = (center, ring[i-1], ring[i])
        bm.faces.new(face[::-1] if reverse else face).material_index = list(colors).index(
            'pink' if i in (0, 1) else 'petal')
save('SupperPetal')

# 湯気用の粒は白い芯が残らないよう、縁に向かって透過させる。
import bpy
from math import sin
from village_geometry import root

size = 96
mist = bpy.data.images.new("BowlSteam", width=size, height=size, alpha=True)
pixels = []
for j in range(size):
    y = 2 * (j + .5) / size - 1
    for i in range(size):
        x = 2 * (i + .5) / size - 1 - .13 * sin(y * 5)
        alpha = max(0, 1 - (x / .62)**2 - y*y)**2
        pixels.extend((1, .95, .88, alpha))
mist.pixels[:] = pixels
mist.filepath_raw = str(root / "Textures/Field/BowlSteam.png")
mist.file_format = 'PNG'
mist.save()
