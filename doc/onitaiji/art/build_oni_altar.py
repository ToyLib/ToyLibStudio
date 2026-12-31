"""第三幕の鬼ヶ島の祭壇。blender -b -P doc/onitaiji/art/build_oni_altar.py"""
import sys
from math import cos, sin, pi
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from village_geometry import box, pole, rock, save

for i in range(3):
    box('slate' if i == 1 else 'charcoal', 0, .2+i*.4, 0, 7-i*.7, .4, 5-i*.8)
    box('granite', 0, .37+i*.4, 0, 7.05-i*.7, .06, 5.05-i*.8)
for side in (-1, 1):
    x = side*2.25
    pole('cedar', (x,1.2,0), (x,4.45,0), .31, .23)
    pole('gold', (x,4.45,0), (x,5,0), .25, 0)
    for y in (1.4, 2.9, 4.3):
        pole('charcoal', (x,y-.13,0), (x,y+.13,0), .35)
        rock('gold', x,y,.34,.12,.12,.08)
save('OniAltar')

for side in (-1, 1):
    x = side*2.25
    for y in (1.5, 2.9):
        pole('charcoal', (x,y,0), (side*.42,2.65,0), .08)
        for i in range(1,8):
            t = i/8
            rock('slate', x*(1-t)+side*.42*t,y*(1-t)+2.65*t,0,.14,.14,.14)
# 二重の縛めと封じ札
for y in (2.54, 2.75):
    points = [(.86*cos(i*pi/10), y, .76*sin(i*pi/10)) for i in range(21)]
    for a,b in zip(points,points[1:]):
        pole('charcoal', a,b,.085)
box('paper',0,2.58,.86,.26,.64,.035)
for y in (2.46,2.62,2.78):
    box('persimmon',0,y,.885,.16,.06,.02)
save('AltarBonds')
