"""封印の底から浮かぶ災い。blender -b -P doc/onitaiji/art/build_island_calamity.py"""
import sys
from math import sin, cos, pi
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from village_geometry import pole, rock, save, rng, materials, colors, bm
from character_rig import Rig

awakened = "--awakened" in sys.argv

# 墨色の煙、紫の火、面の奥で燃える目。
for name, color in [('charcoal','211628'), ('blue','502456'), ('pink','bb285a')]:
    if awakened:
        color = dict(charcoal='291429', blue='92213d', pink='ff612c')[name]
    colors[name] = color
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

# 同じ形状から戦闘用のスキンも作る。部位ごとに新しい頂点を関節へ割り当てる。
rig = Rig(colors)
rig.joint('Root',(0,0,0))
rig.joint('Body',(0,6,0),'Root')
parts = {}
def bind(name):
    for vertex in bm.verts:
        parts.setdefault(vertex, list(rig.bones).index(name))

bind('Body')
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

    arm = 'Left' if side < 0 else 'Right'
    rig.joint(arm,point(4,9,0),'Body')
    bind(arm)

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
rig.joint('Mask',(0,10,1),'Body')
bind('Mask')
if awakened:
    # 胸の核と、背中から扇状に開く三対の刃。
    pole('gold',(0,6,3.8),(0,6,4.4),1.75,1.65,10)
    pole('charcoal',(0,6,4.4),(0,6,4.6),1.4,1.4,10)
    bind('Body')
    rig.joint('Core',(0,6,-4.7),'Body')
    rock('pink',0,6,4.7,1.25,1.25,.7,2)
    rock('paper',0,6,5.34,.33,.84,.14,2)
    bind('Core')
    # 細い予告線と本射は同じ軸を使い、発射中だけ半径を広げる。
    rig.joint('Ray',(0,6,-5.3),'Root')
    pole('pink',(0,6,5.3),(0,6,6.3),1,1,12)
    pole('paper',(0,6,5.3),(0,6,6.32),.7,.7,12)
    bind('Ray')
    for side,wing in [(-1,'WingL'),(1,'WingR')]:
        rig.joint(wing,(side*2,8,2),'Body')
        for i in range(3):
            base = (side*2,8,-2)
            elbow = (side*(5+i),12-i*2,-3)
            tip = (side*(9+i*1.5),19-i*5,-4)
            pole('charcoal',base,elbow,.76,1.2,6)
            pole('blue',elbow,tip,1.35,.02,5)
            pole('gold',(elbow[0],elbow[1],-1.8),tip,.34,.015,5)
            rock('pink',elbow[0],elbow[1],-1.8,.64,.68,.42,2)
        bind(wing)

# Blender の Z-up から glTF の Y-up へ。各面で法線を分ける。
for triangle in bm.calc_loop_triangles():
    for loop in triangle:
        x,y,z = loop.vert.co
        rig.indices.append(len(rig.pos))
        rig.pos.append((x,z,-y))
        rig.norm.append((0,0,0))
        rig.ids.append((parts[loop.vert],0,0,0))
        rig.uv.append(((loop.face.material_index+.5)/len(colors),.5))

def pose(name,t,key,turn,move):
    breath = sin(2*pi*t)
    wind = sin(pi*min(1,t/.48))**2 if name=='Slam' else 0
    strike = sin(pi*max(0,(t-.28)/.72))**2 if name=='Slam' else 0
    recoil = sin(pi*t) if name=='Hit' else 0
    sink = t*t if name=='Fall' else 0
    move('Body',0,.32*breath+.9*wind-1.3*strike-19*sink,-1.1*strike)
    turn('Body',0,4*breath+120*sink)
    if awakened:
        beam = name == 'CoreBeam'
        charge = min(1,t/.6) if beam else 0
        pulse = sin(12*pi*t)**2
        radius = 1+charge*(.45+.45*pulse) if t<.62 else 1
        key('Core','scale',(radius,)*3)
        width = .001
        if beam and t < .8:
            width = .15 if t < .6 else 2.7+.24*pulse
        key('Ray','scale',(width,width,29 if width>.01 else .001))
        unfurl = (1-cos(pi*min(1,t*1.6)))/2 if name=='Unfurl' else 1
        for side,wing in [(-1,'WingL'),(1,'WingR')]:
            key(wing,'scale',(.01+.99*unfurl,)*3)
            flap = sin(3*pi*(t-.1))**2 if name=='WingVolley' else 0
            turn(wing,0,side*(18*(1-unfurl)+6*breath+45*flap),side*(34*(1-unfurl)+5*breath-14*strike+14*charge))
    turn('Mask',12*recoil-9*strike,0,3*breath)
    for side,arm in [(-1,'Left'),(1,'Right')]:
        turn(arm,6*breath+65*wind-25*strike+14*recoil,side*(29*strike-12*wind),side*5*breath)

motions = [('Hover',2.6),('Slam',1.45),('Hit',.28),('Fall',2.2)]
if awakened:
    rig.export('CalamityAwakened',motions+[('Unfurl',2.6),('WingVolley',2.4),('CoreBeam',3.2)],pose)
else:
    rig.export('Calamity',motions,pose)
    save('IslandCalamity')
