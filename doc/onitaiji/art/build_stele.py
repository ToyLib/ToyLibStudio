"""夜の祠の石碑を生成。blender -b -P doc/onitaiji/art/build_stele.py"""
from math import cos, pi, sin
from pathlib import Path
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
from village_geometry import box, pole, rock, save

# 石段に収まる台座と、頂部を丸く削った碑身。
box('slate', 0, .12, 0, 2.75, .24, .8)
box('granite', 0, .28, 0, 2.56, .12, .67)
box('stone', 0, 1.26, 0, 2.36, 1.88, .46)
pole('stone', (0, 2.18, -.226), (0, 2.18, .226), 1.18, n=24)
for side in [-1, 1]:
    for j in range(5):
        rock('moss', side*(1.23-.085*j), .34, .27, .17, .19-.029*j, .12)

# 表裏の浅浮彫。上弦に桃の花、下段に四人の誓いを刻む。
for s in [-1, 1]:
    def stroke(a, b, radius=.024, color='straw', depth=.28):
        pole(color, (*a, s*depth), (*b, s*depth), radius)

    box('slate', 0, 1.32, s*.23, 2.13, 1.79, .05)
    pole('slate', (0, 2.19, s*.22), (0, 2.19, s*.253), 1.065, n=24)
    for x in [-1, 1]:
        stroke((x, .5), (x, 2.18))
    stroke((-1, .5), (1, .5))
    for i in range(16):
        a, b = i*pi/16, (i+1)*pi/16
        stroke((cos(a), 2.18+sin(a)), (cos(b), 2.18+sin(b)))
    for i in range(5):
        a = i*2*pi/5
        x, y = .24*sin(a), 2.61+.24*cos(a)
        pole('gold', (x, y, s*.25), (x, y, s*.32), .135, .118, 12)
    pole('paper', (0, 2.61, s*.25), (0, 2.61, s*.34), .105, .09, 12)
    for x, h in [(-.73, 1.59), (-.25, 1.74), (.25, 1.84), (.73, 1.57)]:
        pole('granite', (x, .71, s*.27), (x, h-.16, s*.27), .208, .105, 6)
        pole('granite', (x, h, s*.25), (x, h, s*.37), .155, .125, 12)
        stroke((x-.15, 1.11), (x+.15, 1.11), .033, 'wheat', .455)
        stroke((x-.11, h-.24), (x+.1, 1.15), .02, 'stone', .425)
    # 剣、術師の杖、鬼の双角、巫女の髪飾り。
    stroke((-.55, .91), (-.91, 1.86), .032, 'paper', .49)
    stroke((-.69, 1.09), (-.55, 1.15), .025, 'gold', .49)
    stroke((-.45, .68), (-.45, 1.96), .023, 'oak', .46)
    rock('gold', -.45, 1.97, s*.46, .066, .066, .054)
    for d in [-1, 1]:
        pole('paper', (.25+d*.095, 1.93, s*.31), (.25+d*.175, 2.18, s*.31), .065, .004)
    rock('stone', .73, 1.75, s*.31, .105, .09, .075)
    stroke((.59, 1.68), (.91, 1.78), .023, 'gold', .38)
save('OathStele')
