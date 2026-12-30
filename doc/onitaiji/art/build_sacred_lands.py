"""三つの土地の景物を再生成。blender -b -P doc/onitaiji/art/build_sacred_lands.py"""
import sys
from pathlib import Path
from math import sin, cos, pi

sys.path.insert(0, str(Path(__file__).resolve().parent))
from village_geometry import bm, box, pole, rock, rng, save

def circle(n):
    for i in range(n):
        a = 2*pi*i/n
        yield sin(a), cos(a)

def rope(a, b, sag, count):
    def point(t):
        return (a[0]+(b[0]-a[0])*t, a[1]+(b[1]-a[1])*t-4*sag*t*(1-t), a[2]+(b[2]-a[2])*t)
    for i in range(16):
        pole('wheat',point(i/16),point((i+1)/16),.083)
    for i in range(count):
        x,y,z = point((i+1)/(count+1))
        for j in range(4):
            box('paper',x+(j%2)*.12,y-.1-j*.17,z,.2,.2,.049)

# 生命の桃を待つ御神木。割れた幹に注連縄を巻き、ひと枝だけ蕾を残す。
for x,z in circle(11):
    pole('bark',(x*.5,2,z*.5),(x*rng.uniform(3,5),-.4,z*rng.uniform(3,5)),.93,.16)
pole('cedar',(0,-1,0),(-.6,5,0),1.85,1.12,11)
pole('bark',(-.6,4.6,0),(.45,9,-.3),1.2,.64)
for i,(x,z) in enumerate(circle(9)):
    y = 4.2+i%4
    a=(-.4,y,0)
    b=(3.4*x,y+1.7,3.2*z)
    c=(6*x,y+2.1,5*z)
    d=(7*x,y+4.1,5.7*z)
    for u,v,r,s in [(a,b,.84,.52),(b,c,.54,.31),(c,d,.32,.1)]:
        pole('bark',u,v,r,s)
    for j in [-1,1]:
        tip=(b[0]+1.4*j*z,y+4.6,b[2]-j*1.4*x)
        pole('cedar',b,tip,.37,.17)
        pole('cedar',tip,(tip[0]+x,y+5.9,tip[2]+z),.18,.03)
    pole('bark',d,(d[0]+1.8*z,d[1]+.4,d[2]-1.8*x),.15,.035)
    if i==1:
        for j in range(6):
            rock('pink',d[0]+rng.uniform(-.7,.7),d[1]+rng.random(),d[2],.39,.31,.4)
for i in range(24):
    def knot(j):
        a=2*pi*j/24
        return (-.32+1.61*sin(a),3+.13*cos(3*a),1.61*cos(a))
    pole('wheat',knot(i),knot(i+1),.16)
    if i%3==0:
        x,y,z=knot(i)
        for j in range(4):
            box('paper',x+.15*(j%2),y-.22-j*.24,z,.25,.27,.1)
save('SacredRoot')

# 群生する薄と野菊。一株を複数回配置する。
for i in range(26):
    x,z=rng.uniform(-2,2),rng.uniform(-1,1)
    h=rng.uniform(.42,1.25)
    pole('moss',(x,-.3,z),(x+.18,h,z),.042,.017,4)
    pole('lime',(x,0,z),(x-.32,h*.7,z+.12),.08,.01,4)
    if i%3:
        pole('wheat',(x+.18,h,z),(x+.52,h+.4,z),.075,.029,5)
    else:
        for dx,dz in circle(5):
            rock('paper',x+.18+.14*dx,h,z+.14*dz,.12,.055,.12)
        rock('gold',x+.18,h+.05,z,.105,.09,.105)
save('SilverGrass')

def cedar(x,z,s,snow):
    pole('cedar',(x,-1.8,z),(x,8*s,z),.44*s,.14*s)
    for i in range(4):
        y=(1.45+1.66*i)*s
        r=(2.34-.39*i)*s
        pole('pine',(x,y,z),(x,y+3.66*s,z),r,0,9)
        if snow:
            pole('foam',(x,y+.54*s,z),(x,y+3.85*s,z),r*.94,0,9)
            for dx,dz in circle(7):
                rock('foam',x+dx*r*.78,y+.58*s,z+dz*r*.78,r*.24,.28*s,r*.24)
for snow in [False,True]:
    cedar(0,0,1,snow)
    save('FrostCedar' if snow else 'PassCedar')

# 雪灯籠と凍結した石標。
for i in range(3):
    x=(i-1)*.9
    h=[2.3,4.5,3.1][i]
    pole('water',(x,-.65,0),(x*1.3,h,0),.74,.49,6)
    pole('shallow',(x*1.3,h,0),(x*1.45,h+.86,0),.5,0,6)
    pole('foam',(x-.12,.2,.58),(x*1.3-.12,h,.45),.065,.018,4)
for dx,dz in circle(9):
    rock('foam',dx*1.16,.06,dz,.8,.57,.8)
save('IceMarker')

# 峠の鳥居。柱の間は歩行できるよう充分に広く取る。
for snow in [False,True]:
    paint='cedar' if snow else 'persimmon'
    for s in [-1,1]:
        x=4*s
        pole('charcoal',(x,-2,0),(x,1.35,0),.56,.49)
        pole(paint,(x,1.25,0),(3.7*s,8,0),.49,.4)
        pole('charcoal',(3.7*s,7.46,0),(3.7*s,7.78,0),.64)
    box(paint,0,6.33,0,10.75,.46,.47)
    box(paint,0,7.91,0,12,.58,.76)
    box('charcoal',0,8.32,0,12.55,.3,1.08)
    if snow:
        box('foam',0,8.56,0,12.65,.28,1.16)
        box('foam',0,6.65,0,10.8,.17,.6)
    box('gold',0,7.09,.4,1.09,1.69,.18)
    box('blue',0,7.09,.52,.94,1.52,.14)
    for x,y in circle(3):
        rock('gold',.23*x,7.09+.25*y,.61,.135,.19,.052)
    rope((-3.9,6.04,0),(3.9,6.04,0),.85,7)
    save('SnowGate' if snow else 'PassGate')

for x,z in circle(6):
    pole('cedar',(0,-.5,0),(x*1.5,4.9,z*1.5),.35,.14)
    for i in range(3):
        rock(['persimmon','gold','reed'][i],x*(3-i),4.6+i*1.1,z*(3-i),2.43,1.38,2.21,2)
pole('bark',(0,-2,0),(0,5.8,0),.66,.39)
save('AutumnMaple')

# 道祖神。赤い前掛け、笠、供え物。
rock('stone',0,.02,0,1.04,.58,.88,2)
pole('granite',(0,.32,0),(0,1.64,0),.62,.42)
rock('stone',0,1.92,0,.59,.64,.56,2)
pole('straw',(0,2.2,0),(0,2.8,0),.91,.1,12)
box('persimmon',0,1.24,.51,.73,.65,.14)
for s in [-1,1]:
    box('charcoal',.2*s,1.94,.528,.18,.04,.055)
    rock('granite',s*.13,1.33,.63,.14,.27,.16,2)
    rock('pink',.48*s,.51,.69,.2,.18,.18,2)
save('PassJizo')

# 各地の外縁。二重の稜線を作り、雪原では雪を頂に載せる。
for area,base,height in [('Meadow',125,29),('Winter',117,54),('Summit',82,62)]:
    for i,(x,z) in enumerate(circle(37)):
        r=base+rng.uniform(-7,17)
        h=height*rng.uniform(.58,1.33)
        c=('haze','peak') if area=='Meadow' else ('mist','slate')
        rock(c[i%2],x*r,-10,z*r,31,h,31)
        if area!='Meadow':
            peak=(x*r,h,z*r)
            pole(c[(i+1)%2],(x*r,-12,z*r),peak,32,0,7)
            pole('foam' if area=='Winter' else 'gravel',(x*r,h-(h+12)*.24,z*r),peak,8,0,7)
    save(area+'Ridge')
