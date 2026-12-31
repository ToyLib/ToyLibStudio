"""鬼ヶ島の砦を再生成。blender -b -P doc/onitaiji/art/build_oni_fort.py"""
import sys
from math import sin, cos, pi
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from village_geometry import box, pole, rock, rng, save


def crest(y, z, r):
    # 三つの土地の鳥居にも刻まれた三粒の紋。
    pole('gold', (0,y,z), (0,y,z+.1), r, r, 12)
    pole('charcoal', (0,y,z+.1), (0,y,z+.16), r*.89, r*.89, 12)
    for x,h in [(0,.4),(-.39,-.26),(.39,-.26)]:
        rock('gold',x*r,y+h*r,z+.18,r*.21,r*.32,.1,2)


# 開門時にはこの両扉だけを消す。
for i in range(16):
    box('cedar' if i%2 else 'bark', (i-7.5)*.54,2.7,0,.535,8.6,.68)
for y in [.6,1.15,5.45,6.6]:
    box('charcoal',0,y,0,8.64,.35,.85)
    for i in range(-5,6):
        rock('gold',i*.76,y,.44,.09,.09,.06)
box('charcoal',0,3,0,.15,8,.78)
crest(3.45,.45,1.52)
save('OniDoors')

# 門柱と破風。左右の角を鬼の面に見立てる。
for s in [-1,1]:
    x=s*4.74
    box('persimmon',x,3.3,0,1.15,9.6,1.65)
    for y in [.55,5.9,7.6]:
        box('charcoal',x,y,0,1.38,1,1.88)
        box('gold',x,y+.32,0,1.4,.11,1.91)
    pole('wheat',(s*3.8,8.1,0),(s*5.2,10,0),.67,.39)
    pole('paper',(s*5.2,10,0),(s*5.7,12,0),.4,0)
    for z in [-1.45,1.45]:
        pole('gold',(0,10,z),(s*6.5,8,z),.13)
    box('persimmon',s*3,6.39,1.04,1.7,.45,.22)
    box('gold',s*3,6.39,1.18,.25,.45,.08)
box('cedar',0,7.33,0,12.5,1.25,2.55)
box('persimmon',0,7.8,0,13.5,.28,3.12)
for i in range(10):
    box('charcoal',0,8+i*.21,0,13.6-i*1.32,.23,3.05)
crest(7.77,1.58,1.04)
save('OniArch')

# 石垣の上に黒い板塀と瓦の笠木。
for row in range(5):
    n=4+row%2
    for i in range(n):
        box(['slate','stone','charcoal'][rng.randrange(3)],(i+.5-n/2)*8.5/n,row*.84-.95,0,
            8.5/n-.04,.82,2.32-row*.17)
for i in range(16):
    box('cedar' if i%2 else 'bark',(i-7.5)*8.5/16,3.4,0,.51,1.85,.68)
for y in [2.66,4.26]:
    box('charcoal',0,y,0,8.5,.25,.93)
for i in range(3):
    box('slate',0,4.47+i*.19,0,8.5,.21,1.7-i*.54)
save('OniRampart')

# 羅刹丸の背後にそびえる封印石。注連縄と紙垂で御神木とつなぐ。
for x,h in [(-4,7),(-2.45,10),(2.45,9),(4,6)]:
    pole('slate',(x,-2,0),(x*1.32,h,0),1.8,.28,5)
pole('charcoal',(0,-3,0),(0,12,0),3.63,2.19,7)
pole('charcoal',(0,12,0),(-.74,14,0),2.19,0,7)
crest(8.7,2.98,1.89)
for i in range(16):
    def point(t):
        return (t,6.2+.064*t*t,3.85-.065*t*t)
    pole('wheat',point((i-8)*.63),point((i-7)*.63),.16)
for i in range(-3,4):
    x,y,z=point(i*1.32)
    for j in range(4):
        box('paper',x+.17*(j%2),y-.28-j*.28,z,.36,.34,.08)
save('OniSeal')

# 海面に突き出す玄武岩。正面には遠くの岩峰、左右には海の見える切れ目を残す。
for i in range(32):
    a=2*pi*i/32
    if abs(sin(a))>.91:
        continue
    x,z=sin(a)*86,cos(a)*86
    for j in range(4):
        p=(x+rng.uniform(-7,7),-10,z+rng.uniform(-7,7))
        color = rng.choice(['charcoal','slate','blue'])
        top = (p[0]*1.08,rng.uniform(9,42),p[2])
        # Blender の -Y が出力時の +Z。舟と上陸路の左右に岩の半径分も余白を取る。
        # 抽選後に除外し、他の岩の位置と色は維持する。
        if p[2] < 0 and abs(p[0]) < 18:
            continue
        pole(color,p,top,9,.65,6)
save('OniReef')

# 参道の幟。金の紋と二股の裾。
pole('charcoal',(0,-2,0),(0,8,0),.14)
pole('gold',(0,8,0),(0,8.8,0),.24,0)
box('cedar',0,7.6,0,2.6,.16,.16)
box('persimmon',0,5.4,0,2,4.3,.1)
for s in [-1,1]:
    box('persimmon',s*.56,2.85,0,.88,.86,.1)
    box('gold',s*.87,5.05,.06,.06,4.9,.04)
crest(6,.06,.72)
save('OniBanner')
