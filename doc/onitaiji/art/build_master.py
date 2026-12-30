"""鬼退治の師匠モデルを生成。Python 3、外部依存なし。"""
import json, struct, zlib
from math import sin, cos, pi, sqrt
from pathlib import Path

colors = dict(skin='de955e', chin='c9784e', nose='e58855', blush='bc6741', iris='653520',
              ink='281c25', white='fff3dc', grey='dfcdbb', hair='f4e6cc', robe='384567',
              lapel='526183', fold='28334e', cape='29273e', hem='403a51', cream='e6d0ab',
              belt='ce8832', gold='fac662', rust='a45a2c', rope='d96542', pants='54404a',
              bark='693e28', wood='985f37', sole='8e562b', straw='d6994e')
bones = {}
def joint(name, p, parent=None):
    bones[name] = (p, parent)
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
pos, norm, uv, ids, indices = [], [], [], [], []
def add(a,b): return tuple(x+y for x,y in zip(a,b))
def sub(a,b): return tuple(x-y for x,y in zip(a,b))
def mul(a,k): return tuple(x*k for x in a)
def unit(a): return mul(a,1/max(1e-10,sqrt(sum(x*x for x in a))))
def cross(a,b):
    x,y,z=a
    i,j,k=b
    return y*k-z*j,z*i-x*k,x*j-y*i

# 輪郭に沿って断面をつなぎ、色ごとにパレットの中央を参照する。
def sweep(c, path, n=12, closed=False):
    start=len(pos)
    u=None
    for i,(x,y,z,r,*rest) in enumerate(path):
        a=path[i-1 if i or closed else 0][:3]
        b=path[(i+1)%len(path) if closed else min(i+1,len(path)-1)][:3]
        t=unit(sub(b,a))
        if u is None: u=(1,0,0) if abs(t[0])<.93 else (0,0,1)
        v=unit(cross(t,u))
        u=cross(v,t)
        for j in range(n):
            angle=2*pi*j/n
            p=add(mul(u,r*cos(angle)),mul(v,(rest[0] if rest else r)*sin(angle)))
            pos.append(add((x,y,z),p))
            norm.append([0.,0.,0.])
            uv.append(((list(colors).index(c)+.5)/len(colors),.5))
            ids.append((list(bones).index(bone),0,0,0))
    for i in range(len(path)-int(not closed)):
        for j in range(n):
            a=start+n*i+j
            b=start+n*i+(j+1)%n
            k=n*((i+1)%len(path)-i)
            indices.extend((a,b,a+k,b,b+k,a+k))
    if not closed:
        for j in range(1,n-1):
            h=len(pos)-n
            indices.extend((start,start+j+1,start+j,h,h+j,h+j+1))
def ball(c,x,y,z,w,h,d,n=12):
    m=max(5,n//2)
    sweep(c,[(x,y-h*cos(i*pi/m),z,w*max(.005,sin(i*pi/m)),d*max(.005,sin(i*pi/m))) for i in range(m+1)],n)
def ring(c,x,y,z,r,thick):
    sweep(c,[(x+r*cos(i*pi/10),y+r*sin(i*pi/10),z,thick) for i in range(20)],8,True)
for s,side in [(-1,'R'),(1,'L')]:
    x=s*.255
    bone='Leg.'+side
    joint(bone,(x,1.04,0),'Hip')
    sweep('pants',[(x,.48,0,.12),(x,.55,0,.205),(x,.73,0,.194),(x,1.08,0,.181)])
    bone='Shin.'+side
    joint(bone,(x,.55,0),'Leg.'+side)
    sweep('cream',[(x,.1,0,.102),(x,.5,0,.132),(x,.57,0,.116)])
    for i in range(3):
        for sign in (-1,1):
            sweep('sole',[(x-.118,.22+i*.112-sign*.053,.07,.012),(x,.22+i*.112,.155,.014),(x+.118,.22+i*.112+sign*.053,.07,.012)],7)
    bone='Foot.'+side
    joint(bone,(x,.135,0),'Shin.'+side)
    ball('sole',x,.048,.076,.165,.048,.298,16)
    ball('straw',x,.073,.076,.165,.038,.298,16)
    ball('skin',x,.123,.055,.138,.079,.213)
    for j in range(5): ball('skin',x+s*(j-2)*.054,.12,.295-.012*j,.036,.037,.057,8)
    for sign in (-1,1):
        sweep('straw',[(x+sign*.145,.08,.105,.027),(x+sign*.09,.196,.15,.03),(x,.173,.237,.028)])
    bone='Arm.'+side
    joint(bone,(s*.45,1.97,0),'Spine')
    sweep('robe',[(s*.74,1.24,.035,.235,.3),(s*.67,1.55,0,.227,.26),(s*.47,1.97,0,.195,.21)])
    sweep('cream',[(s*.748,1.225,.035,.20,.256),(s*.73,1.28,.035,.205,.27)])
    bone='Forearm.'+side
    joint(bone,(s*.7,1.49,.025),'Arm.'+side)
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
bone='Hip'
sweep('robe',[(0,.788,0,.579,.47),(0,1.3,0,.425,.31),(0,1.48,0,.424,.313)],20)
sweep('fold',[(0,.782,0,.58,.471),(0,.814,0,.575,.466)],20)
bone='Spine'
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
bone='Staff'
sweep('bark',[(-.94,0,.445,.043),(-.913,.39,.45,.035),(-.965,.96,.46,.044),(-.92,1.64,.46,.043),(-.9,2.41,.46,.039),(-.93,2.786,.46,.057),(-.902,2.825,.46,.034)])
sweep('wood',[(-.912,2.631,.46,.052),(-1.115,2.78,.46,.057),(-1.124,2.862,.46,.031)])
for y in (1.47,1.79,2.567): ball('belt',-.919,y,.46,.054,.024,.055)
bone='Rings'
for i in range(3):
    ring('gold',-1.12,2.64-i*.157,.46,.067,.014)
    ball('belt',-1.12,2.72-i*.157,.46,.018,.042,.018)
bone='Head'
ball('hair',0,2.51,-.084,.49,.457,.409,24)
ball('skin',0,2.535,.121,.456,.481,.433,32)
for s in (-1,1):
    ball('skin',s*.442,2.448,.084,.105,.141,.088)
    ball('chin',s*.463,2.45,.148,.062,.084,.037)
    for i in range(4):
        x=s*(.42-.078*i)
        sweep('hair',[(x,2.69,-.052-i*.062,.092),(x+s*.047,2.414,-.09-i*.063,.114),(x+s*.087,2.237,-.14-i*.053,.075),(x+s*.155,2.219,-.234-i*.046,.005)])
    sweep('white',[(s*.451,2.54,.173,.022),(s*.408,2.722,.22,.063),(s*.316,2.804,.24,.012)])
    ball('skin',s*.212,2.414,.412,.18,.118,.084,16)
    sweep('white',[(s*.054,2.681,.534,.009),(s*.13,2.719,.516,.047),(s*.219,2.699,.479,.052),(s*.294,2.644,.436,.031),(s*.32,2.624,.405,.003)])
    sweep('ink',[(s*.077,2.519,.549,.006),(s*.133,2.554,.544,.014),(s*.193,2.561,.516,.015),(s*.25,2.541,.483,.011),(s*.293,2.512,.457,.004)],8)
    sweep('blush',[(s*.197,2.497,.504,.005),(s*.253,2.492,.479,.006),(s*.292,2.499,.451,.002)],7)
    bone='Eyes'
    ball('cream',s*.166,2.524,.531,.086,.042,.021,16)
    ball('iris',s*.171,2.527,.547,.04,.04,.013)
    ball('ink',s*.171,2.527,.557,.022,.027,.01)
    ball('white',s*.158,2.541,.566,.009,.009,.005,8)
    bone='Head'
    sweep('white',[(s*.012,2.404,.567,.036),(s*.114,2.364,.556,.072),(s*.242,2.318,.505,.07),(s*.372,2.325,.444,.042),(s*.448,2.393,.396,.004)])
ball('nose',0,2.457,.553,.13,.09,.099,20)
ball('skin',0,2.478,.578,.106,.064,.077,16)
bone='Jaw'
ball('ink',0,2.293,.553,.126,.023,.028)
bone='Beard'
sweep('grey',[(0,2.32,.36,.339,.188),(0,2.098,.391,.241,.16),(0,1.885,.456,.043,.047)])
for i in range(-3,4):
    x=i*.081
    sweep('hair' if i%2 else 'white',[(x,2.29,.502-abs(x)*.334,.059),(x*.92,2.162,.521-abs(x)*.3,.092),(x*.744,2.032+.025*abs(i),.487,.066),(x*.649+.027,1.837+.083*abs(i),.498,.002)])
bone='Knot'
ball('cape',0,2.962,-.09,.155,.094,.142)
for i in range(-2,3):
    sweep('hair',[(0,2.958,-.093,.054),(i*.053,3.11,-.139,.09),(i*.092,3.144,-.24,.072),(i*.107,3.113,-.368,.003)])
for s in (-1,1): sweep('fold',[(0,2.963,-.168,.046),(s*.147,2.77,-.442,.043),(s*.156,2.606,-.47,.05,.021)])

# glTF 2.0。各関節の原点はバインド姿勢のワールド座標で指定。
for i in range(0,len(indices),3):
    a,b,c=indices[i:i+3]
    face=cross(sub(pos[b],pos[a]),sub(pos[c],pos[a]))
    for j in (a,b,c): norm[j]=add(norm[j],face)
norm=list(map(unit,norm))
buf=bytearray()
views,acc,nodes,clips=[],[],[],[]
def view(data):
    views.append(dict(buffer=0,byteOffset=len(buf),byteLength=len(data)))
    buf.extend(data)
    buf.extend(bytes(-len(buf)%4))
    return len(views)-1
def data(rows,fmt='f',bounds=False):
    n=len(rows[0])
    pack=struct.Struct('<'+str(n)+fmt).pack
    index=view(b''.join(pack(*row) for row in rows))
    desc=dict(bufferView=index,count=len(rows),componentType={'f':5126,'H':5123,'B':5121}[fmt],type={1:'SCALAR',2:'VEC2',3:'VEC3',4:'VEC4',16:'MAT4'}[n])
    if bounds: desc.update(min=list(map(min,zip(*rows))),max=list(map(max,zip(*rows))))
    acc.append(desc)
    return len(acc)-1
ibm=[]
for name,((x,y,z),parent) in bones.items():
    node=dict(name=name,translation=sub((x,y,z),bones[parent][0]) if parent else (x,y,z))
    if parent: nodes[list(bones).index(parent)].setdefault('children',[]).append(len(nodes))
    nodes.append(node)
    ibm.append((1,0,0,0,0,1,0,0,0,0,1,0,-x,-y,-z,1))
nodes.append(dict(name='Master',mesh=0,skin=0))
attr=dict(POSITION=data(pos,bounds=True),NORMAL=data(norm),TEXCOORD_0=data(uv),JOINTS_0=data(ids,'B'),WEIGHTS_0=data([(1,0,0,0)]*len(pos)))
primitive=dict(attributes=attr,indices=data([(i,) for i in indices],'H'),material=0)
def chunk(tag,body):
    return struct.pack('>I',len(body))+tag+body+struct.pack('>I',zlib.crc32(tag+body))
line=bytes(1)+b''.join(bytes.fromhex(c)*8 for c in colors.values())
png=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',len(colors)*8,8,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(line*8))+chunk(b'IEND',b'')

# 回転は度数、時間は秒。片足の接地と杖の上下を歩調に合わせる。
for name,duration in [('Idle',4),('Walk',1.24),('Run',.76),('Talk',3.2),('Bow',2.6),('StaffTap',1.6),('Regret',4.8),('InspectArm',3.6)]:
    tracks={}
    def key(b,path,v):
        tracks.setdefault((b,path),[]).append(v)
    def turn(b,x=0,y=0,z=0):
        a,beta,c=[i*pi/360 for i in (x,y,z)]
        l,m,n=map(sin,(a,beta,c))
        u,v,w=map(cos,(a,beta,c))
        key(b,'rotation',(l*v*w-u*m*n,u*m*w+l*v*n,u*v*n-l*m*w,u*v*w+l*m*n))
    def move(b,x=0,y=0,z=0):
        p,parent=bones[b]
        key(b,'translation',add(sub(p,bones[parent][0]),(x,y,z)))
    for frame in range(49):
        t=frame/48
        a=2*pi*t
        f,g,h=sin(a),cos(a),(1-cos(a))/2
        walk=name in ('Walk','Run')
        stride={'Walk':22,'Run':29}.get(name,0)
        bow=h if name=='Bow' else 0
        regret=name=='Regret'
        talk=name=='Talk'
        inspect=h if name=='InspectArm' else 0
        tap=sin(pi*t/.48)**2 if name=='StaffTap' and t<.48 else 0
        lift=.16*tap+(.092*h if walk else 0)
        # 支持脚の傾きで短くなる分だけ腰を下げ、接地中の草履を床に合わせる。
        hip_y=.905*(cos(stride*f*pi/180)-1) if walk else 0
        move('Hip',.025*g if walk else 0,hip_y)
        move('Spine',0,0 if walk else .012*f,0)
        turn('Spine',1.2*f+18*bow+4*inspect+(5 if name=='Run' else 0),stride*.12*f,1.1*f)
        turn('Head',2*f+12*bow+14*inspect+(5+3*h if regret else 0)+(5*sin(3*a) if talk else 0),-4*f+18*inspect,2*g)
        turn('Beard',-17*bow-3*sin(a-.4)-7*inspect)
        turn('Knot',5*sin(a-.6))
        key('Eyes','scale',(1, .73+.24*h if regret else .01,1 if regret else .01))
        move('Eyes',0,0,0 if regret else -.16)
        key('Jaw','scale',(1,1+1.7*sin(a*4)**2 if talk else 1,1))
        move('Staff',0,lift,.12*f if walk else 0)
        turn('Rings',12*sin(a+.4) if walk else 3*f,0,5*f+15*tap)
        turn('Arm.R',-6*bow,0,-3*bow)
        move('Forearm.R',0,lift-hip_y,.12*f-.115*bow if walk else -.115*bow)
        turn('Arm.L',stride*.68*f-(18*h if talk else 0)-16*inspect,0,8*inspect+6*h*talk)
        turn('Forearm.L',-54*h*talk-94*inspect,-45*inspect,10*h*talk)
        for s,side in [(-1,'R'),(1,'L')]:
            bend=stride*max(0,s*g)*1.12
            turn('Leg.'+side,-s*stride*f-.42*bend-6*bow)
            turn('Shin.'+side,bend+10*bow)
            turn('Foot.'+side,s*stride*f-.58*bend-4*bow)
    times=data([(duration*i/48,) for i in range(49)],bounds=True)
    samplers,channels=[],[]
    for (b,path),values in tracks.items():
        channels.append(dict(sampler=len(samplers),target=dict(node=list(bones).index(b),path=path)))
        samplers.append(dict(input=times,output=data(values)))
    clips.append(dict(name=name,channels=channels,samplers=samplers))
doc=dict(asset=dict(version='2.0',generator='OniTaiji Master'),scene=0,scenes=[dict(nodes=[0,len(bones)])],nodes=nodes,
         skins=[dict(joints=list(range(len(bones))),skeleton=0,inverseBindMatrices=data(ibm))],
         meshes=[dict(name='Master',primitives=[primitive])],animations=clips,materials=[dict(pbrMetallicRoughness=dict(baseColorTexture=dict(index=0),metallicFactor=0,roughnessFactor=.88))],
         images=[dict(bufferView=view(png),mimeType='image/png')],textures=[dict(source=0,sampler=0)],samplers=[dict(magFilter=9728,minFilter=9728)],
         bufferViews=views,accessors=acc,buffers=[dict(byteLength=len(buf))])
js=json.dumps(doc,separators=(',',':')).encode()
js+=b' '*(-len(js)%4)
out=Path(__file__).resolve().parents[3]/'Game/OniTaiji/KitGear/Models/Field/Master.glb'
out.write_bytes(struct.pack('<4sIII4s',b'glTF',2,28+len(js)+len(buf),len(js),b'JSON')+js+struct.pack('<I4s',len(buf),b'BIN\0')+buf)
print(out,len(pos),len(indices)//3,len(bones))
