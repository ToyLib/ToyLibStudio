"""鬼退治の師匠モデルを生成。Python 3、外部依存なし。"""
import sys
from math import sin, cos, pi
from character_rig import Rig, palette

# --young は清流の回想用。胸の紋と杖は現在の師匠と共通。
young = '--young' in sys.argv
rig=Rig(dict(palette, hair='302536', robe='315169', lapel='537684') if young else palette)
joint,sweep,ball,ring=rig.joint,rig.sweep,rig.ball,rig.ring
joint('Root',(0,0,0))
joint('Hip',(0,1,0),'Root')
joint('Spine',(0,1.36,0),'Hip')
joint('Head',(0,2.14,.07),'Spine')
joint('Beard',(0,2.32,.52),'Head')
joint('Eyes',(0,2.53,.528),'Head')
joint('Jaw',(0,2.34,.54),'Head')
joint('Knot',(0,2.92,-.09),'Head')
joint('Staff',(-.92,1.64,.46),'Root')
joint('Rings',(-1.12,2.75,.46),'Staff')
for s,side in [(-1,'R'),(1,'L')]:
    x=s*.255
    rig.bone='Leg.'+side
    joint(rig.bone,(x,1.04,0),'Hip')
    sweep('pants',[(x,.48,0,.12),(x,.55,0,.205),(x,.73,0,.194),(x,1.08,0,.181)])
    rig.bone='Shin.'+side
    joint(rig.bone,(x,.55,0),'Leg.'+side)
    sweep('cream',[(x,.1,0,.102),(x,.5,0,.132),(x,.57,0,.116)])
    for i in range(3):
        for sign in (-1,1):
            sweep('sole',[(x-.118,.22+i*.112-sign*.053,.07,.012),(x,.22+i*.112,.155,.014),(x+.118,.22+i*.112+sign*.053,.07,.012)],7)
    rig.bone='Foot.'+side
    joint(rig.bone,(x,.135,0),'Shin.'+side)
    ball('sole',x,.048,.076,.165,.048,.298,16)
    ball('straw',x,.073,.076,.165,.038,.298,16)
    ball('skin',x,.123,.055,.138,.079,.213)
    for j in range(5): ball('skin',x+s*(j-2)*.054,.12,.295-.012*j,.036,.037,.057,8)
    for sign in (-1,1):
        sweep('straw',[(x+sign*.145,.08,.105,.027),(x+sign*.09,.196,.15,.03),(x,.173,.237,.028)])
    rig.bone='Arm.'+side
    joint(rig.bone,(s*.45,1.97,0),'Spine')
    sweep('robe',[(s*.74,1.24,.035,.235,.3),(s*.67,1.55,0,.227,.26),(s*.47,1.97,0,.195,.21)])
    sweep('cream',[(s*.748,1.225,.035,.20,.256),(s*.73,1.28,.035,.205,.27)])
    rig.bone='Forearm.'+side
    joint(rig.bone,(s*.7,1.49,.025),'Arm.'+side)
    hx,hy,hz=(-.92,1.64,.46) if s<0 else (.82,1.105,.115)
    sweep('skin',[(s*.7,1.46,.03,.117),(hx,hy,hz,.084)])
    if s<0:
        sweep('robe',[(-.69,1.45,0,.21),(-.79,1.53,.32,.234)])
        sweep('cream',[(-.79,1.53,.32,.205),(-.8,1.54,.343,.2)])
    ball('skin',hx,hy,hz,.118,.13,.102)
    for j in range(4):
        if s<0: ball('skin',hx+.02,hy+.081-j*.055,hz+.077,.094,.035,.054)
        else: ball('skin',hx+(j-1.5)*.044,hy-.103+abs(j-1)*.013,hz+.045,.028,.089,.043)
    ball('skin',hx-.082*s,hy-.01,hz+.094,.05,.076,.047)
rig.bone='Hip'
sweep('robe',[(0,.788,0,.579,.47),(0,1.3,0,.425,.31),(0,1.48,0,.424,.313)],20)
sweep('fold',[(0,.782,0,.58,.471),(0,.814,0,.575,.466)],20)
rig.bone='Spine'
sweep('robe',[(0,1.29,0,.406,.308),(0,1.91,0,.551,.38),(0,2.127,0,.35,.292)],20)
for s in [-1,1]:
    sweep('lapel',[(s*.29,2.09,.2,.064),(s*.14,1.79,.345,.051),(-s*.155,1.51,.29,.05)])
sweep('belt',[(0,1.29,0,.463,.354),(0,1.485,0,.46,.356)],20)
sweep('gold',[(0,1.36,0,.472,.361),(0,1.406,0,.473,.365)],20)
for s in [-1,1]:
    sweep('belt',[(.09,1.39,.381,.05),(.09+s*.126,1.18,.424,.078),(.09+s*.16,1.01+s*.088,.431,.09,.035)])
ball('gold',.09,1.38,.388,.093,.093,.065)
for y,c in [(1.747,'hem'),(1.835,'cape')]:
    sweep(c,[(0,y,0,.669,.402),(0,y+.112,0,.694,.423),(0,y+.32,0,.459,.338),(0,y+.37,0,.355,.305)],24)
sweep('rope',[(-.236,1.836,.414,.018),(-.072,1.708,.431,.018),(.13,1.68,.383,.018),(.374,1.804,.334,.018)])
for s in [-1,1]:
    sweep('rope',[(-.232,1.84,.436,.015),(-.225+s*.038,1.599+s*.046,.438,.023)])
for i in range(5):
    a=i*2*pi/5
    ball('belt',-.246+.075*sin(a),1.866+.075*cos(a),.43,.058,.057,.031)
ball('gold',-.246,1.866,.46,.043,.043,.034)
rig.bone='Staff'
sweep('bark',[(-.94,0,.445,.043),(-.913,.39,.45,.035),(-.965,.96,.46,.044),(-.92,1.64,.46,.043),(-.9,2.41,.46,.039),(-.93,2.786,.46,.057),(-.902,2.825,.46,.034)])
sweep('wood',[(-.912,2.631,.46,.052),(-1.115,2.78,.46,.057),(-1.124,2.862,.46,.031)])
for y in (1.47,1.79,2.567): ball('belt',-.919,y,.46,.054,.024,.055)
rig.bone='Rings'
for i in range(3):
    ring('gold',-1.12,2.64-i*.157,.46,.067,.014)
    ball('belt',-1.12,2.72-i*.157,.46,.018,.042,.018)
rig.bone='Head'
ball('hair',0,2.51,-.084,.49,.457,.409,24)
ball('skin',0,2.535,.121,.456,.481,.433,32)
if young:
    ball('hair',0,2.807,.047,.467,.258,.44,28)
    for s in [-1,1]:
        sweep('hair',[(s*.024,2.986,.258,.085),(s*.151,2.892,.384,.097),
                      (s*.25,2.828,.405,.052),(s*.315,2.766,.389,.006)])
for s in (-1,1):
    ball('skin',s*.442,2.448,.084,.105,.141,.088)
    ball('chin',s*.463,2.45,.148,.062,.084,.037)
    for i in range(4):
        x=s*(.42-.078*i)
        sweep('hair',[(x,2.69,-.052-i*.062,.092),(x+s*.047,2.414,-.09-i*.063,.114),(x+s*.087,2.237,-.14-i*.053,.075),(x+s*.155,2.219,-.234-i*.046,.005)])
    sweep('hair' if young else 'white',[(s*.451,2.54,.173,.022),(s*.408,2.722,.22,.063),(s*.316,2.804,.24,.012)])
    ball('skin',s*.212,2.414,.412,.18,.118,.084,16)
    sweep('hair' if young else 'white',[(s*.054,2.681,.534,.009),(s*.13,2.719,.516,.047),(s*.219,2.699,.479,.052),(s*.294,2.644,.436,.031),(s*.32,2.624,.405,.003)])
    sweep('ink',[(s*.077,2.519,.549,.006),(s*.133,2.554,.544,.014),(s*.193,2.561,.516,.015),(s*.25,2.541,.483,.011),(s*.293,2.512,.457,.004)],8)
    sweep('blush',[(s*.197,2.497,.504,.005),(s*.253,2.492,.479,.006),(s*.292,2.499,.451,.002)],7)
    rig.bone='Eyes'
    ball('cream',s*.166,2.524,.531,.086,.042,.021,16)
    ball('iris',s*.171,2.527,.547,.04,.04,.013)
    ball('ink',s*.171,2.527,.557,.022,.027,.01)
    ball('white',s*.158,2.541,.566,.009,.009,.005,8)
    rig.bone='Head'
    if young:
        sweep('hair',[(s*.31,2.91,.246,.107),(s*.37,2.71,.31,.078),(s*.41,2.44,.29,.009)])
    else:
        sweep('white',[(s*.012,2.404,.567,.036),(s*.114,2.364,.556,.072),(s*.242,2.318,.505,.07),(s*.372,2.325,.444,.042),(s*.448,2.393,.396,.004)])
ball('nose',0,2.457,.553,.13,.09,.099,20)
ball('skin',0,2.478,.578,.106,.064,.077,16)
rig.bone='Jaw'
if young:
    ball('ink',0,2.315,.496,.092,.014,.018)
else:
    ball('ink',0,2.293,.553,.126,.023,.028)
    rig.bone='Beard'
    sweep('grey',[(0,2.32,.36,.339,.188),(0,2.098,.391,.241,.16),(0,1.885,.456,.043,.047)])
    for i in range(-3,4):
        x=i*.081
        sweep('hair' if i%2 else 'white',[(x,2.29,.502-abs(x)*.334,.059),(x*.92,2.162,.521-abs(x)*.3,.092),(x*.744,2.032+.025*abs(i),.487,.066),(x*.649+.027,1.837+.083*abs(i),.498,.002)])
rig.bone='Knot'
ball('cape',0,2.962,-.09,.155,.094,.142)
for i in range(-2,3):
    sweep('hair',[(0,2.958,-.093,.054),(i*.053,3.11,-.139,.09),(i*.092,3.144,-.24,.072),(i*.107,3.113,-.368,.003)])
for s in (-1,1): sweep('fold',[(0,2.963,-.168,.046),(s*.147,2.77,-.442,.043),(s*.156,2.606,-.47,.05,.021)])

# 回転は度数、時間は秒。片足の接地と杖の上下を歩調に合わせる。
motions=[('Idle',4),('Walk',1.24),('Run',.76),('Talk',3.2),('Bow',2.6),('StaffTap',1.6),('Regret',4.8),('InspectArm',3.6)]

# 既存クリップの番号は保ち、現在の師匠にだけ戦闘用の動作を足す。
if not young:
    motions.extend([('StaffStrike',1.04), ('Flinch',.32)])

def pose(name,t,key,turn,move):
    a=2*pi*t
    f,g,h=sin(a),cos(a),(1-cos(a))/2
    walk=name in ('Walk','Run')
    stride={'Walk':22,'Run':29}.get(name,0)
    bow=h if name=='Bow' else 0
    regret=name=='Regret'
    talk=name=='Talk'
    inspect=h if name=='InspectArm' else 0
    tap=sin(pi*t/.48)**2 if name=='StaffTap' and t<.48 else 0
    # 杖を引き、前に振り下ろしてから構えに戻す。
    strike = name == 'StaffStrike'
    wind = sin(pi*t/.32)**2 if strike and t < .32 else 0
    swing = sin(pi*(t-.22)/.78)**2 if strike and t > .22 else 0
    recoil = sin(pi*t)**2 if name == 'Flinch' else 0
    reach = .36*swing-.16*wind
    lift=.21*wind+.16*tap+(.092*h if walk else 0)
    # 支持脚の傾きで短くなる分だけ腰を下げ、接地中の草履を床に合わせる。
    hip_y=.905*(cos(stride*f*pi/180)-1) if walk else 0
    move('Hip',.025*g if walk else 0,hip_y)
    move('Spine',0,0 if walk else .012*f,0)
    turn('Spine',12*swing-8*wind-14*recoil+1.2*f+18*bow+4*inspect+(5 if name=='Run' else 0),stride*.12*f,1.1*f)
    # 背の高い羅刹丸へ顔を向け、別れの一礼では視線を落とす。
    gaze = -12 if young and name=='Idle' else 0
    turn('Head',-9*recoil-8*swing+gaze+2*f+12*bow+14*inspect+(5+3*h if regret else 0)+(5*sin(3*a) if talk else 0),-4*f+18*inspect,2*g)
    turn('Beard',-17*bow-3*sin(a-.4)-7*inspect)
    turn('Knot',5*sin(a-.6))
    key('Eyes','scale',(1, .73+.24*h if regret or young else .01,1 if regret or young else .01))
    move('Eyes',0,0,0 if regret or young else -.16)
    key('Jaw','scale',(1,1+1.7*sin(a*4)**2 if talk else 1,1))
    move('Staff',0,lift,.12*f if walk else reach)
    if strike:
        turn('Staff',84*swing-22*wind,0,-14*swing)
    turn('Rings',12*sin(a+.4) if walk else 3*f,0,5*f+15*tap)
    turn('Arm.R',-6*bow,0,-3*bow)
    move('Forearm.R',0,lift-hip_y,.12*f-.115*bow if walk else reach-.115*bow)
    turn('Arm.L',-28*recoil+24*swing+stride*.68*f-(18*h if talk else 0)-16*inspect,0,8*inspect+6*h*talk)
    turn('Forearm.L',-54*h*talk-94*inspect,-45*inspect,10*h*talk)
    for s,side in [(-1,'R'),(1,'L')]:
        bend=stride*max(0,s*g)*1.12
        turn('Leg.'+side,-s*stride*f-.42*bend-6*bow)
        turn('Shin.'+side,bend+10*bow)
        turn('Foot.'+side,s*stride*f-.58*bend-4*bow)

rig.export('YoungMaster' if young else 'Master',motions,pose)
