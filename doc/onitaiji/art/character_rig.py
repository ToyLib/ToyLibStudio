import json, struct, zlib
from math import sin, cos, pi, sqrt
from pathlib import Path

palette = dict(skin='de955e', chin='c9784e', nose='e58855', blush='bc6741', iris='653520',
              ink='281c25', white='fff3dc', grey='dfcdbb', hair='f4e6cc', robe='384567',
              lapel='526183', fold='28334e', cape='29273e', hem='403a51', cream='e6d0ab',
              belt='ce8832', gold='fac662', rust='a45a2c', rope='d96542', pants='54404a',
              bark='693e28', wood='985f37', sole='8e562b', straw='d6994e')
def add(a,b): return tuple(x+y for x,y in zip(a,b))
def sub(a,b): return tuple(x-y for x,y in zip(a,b))
def mul(a,k): return tuple(x*k for x in a)
def unit(a): return mul(a,1/max(1e-10,sqrt(sum(x*x for x in a))))
def cross(a,b):
    x,y,z=a
    i,j,k=b
    return y*k-z*j,z*i-x*k,x*j-y*i


class Rig:
    """各部品を現在の関節に取り付け、1メッシュのスキンとして出力する。"""
    def __init__(self, colors):
        self.colors=colors
        self.bones={}
        self.hidden=set()
        self.ellipsoids=[]
        self.pos,self.norm,self.uv,self.ids,self.indices=[],[],[],[],[]

    def joint(self, name, p, parent=None):
        self.bones[name]=(p,parent)

    # 輪郭に沿って断面をつなぎ、色ごとにパレットの中央を参照する。
    def sweep(self,c, path, n=12, closed=False, split_caps=True):
        start=len(self.pos)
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
                self.pos.append(add((x,y,z),p))
                self.norm.append([0.,0.,0.])
                self.uv.append(((list(self.colors).index(c)+.5)/len(self.colors),.5))
                self.ids.append((list(self.bones).index(self.bone),0,0,0))
        for i in range(len(path)-int(not closed)):
            for j in range(n):
                a=start+n*i+j
                b=start+n*i+(j+1)%n
                k=n*((i+1)%len(path)-i)
                self.indices.extend((a,b,a+k,b,b+k,a+k))
        if not closed:
            # 端面を側面から分離し、薄い帯や裾の法線が端面に引かれるのを防ぐ。
            lower, upper = start, len(self.pos)-n
            if split_caps:
                lower = len(self.pos)
                upper = lower + n
                for values in (self.pos, self.norm, self.uv, self.ids):
                    values.extend(values[start:start+n] + values[lower-n:lower])
            for j in range(1,n-1):
                self.indices.extend((lower, lower+j+1, lower+j, upper, upper+j, upper+j+1))

    def ball(self,c,x,y,z,w,h,d,n=12):
        start = len(self.pos)
        m=max(5,n//2)
        self.sweep(c,[(x,y-h*cos(i*pi/m),z,w*max(.005,sin(i*pi/m)),d*max(.005,sin(i*pi/m))) for i in range(m+1)],n,split_caps=False)
        self.ellipsoids.append((start, len(self.pos), (x,y,z), (w,h,d)))

    def ring(self,c,x,y,z,r,thick):
        self.sweep(c,[(x+r*cos(i*pi/10),y+r*sin(i*pi/10),z,thick) for i in range(20)],8,True)

    def export(self, character, motions, pose):
        pos,norm,uv,ids,indices=self.pos,self.norm,self.uv,self.ids,self.indices
        bones,colors=self.bones,self.colors
        # glTF 2.0。各関節の原点はバインド姿勢のワールド座標で指定。
        for i in range(0,len(indices),3):
            a,b,c=indices[i:i+3]
            face=cross(sub(pos[b],pos[a]),sub(pos[c],pos[a]))
            for j in (a,b,c): norm[j]=add(norm[j],face)
        # 薪の切り口など、扁平な楕円体にも滑らかな外向きの法線を与える。
        for start, end, center, radii in self.ellipsoids:
            for i in range(start, end):
                norm[i] = tuple(v/(r*r) for v,r in zip(sub(pos[i], center), radii))
        norm=list(map(unit,norm))
        # 出力精度で全頂点が面と同じ側を向いていることを検査する。
        def float3(v):
            return struct.unpack('<3f', struct.pack('<3f', *v))
        points = list(map(float3, pos))
        normals = list(map(float3, norm))
        for i in range(0, len(indices), 3):
            a, b, c = indices[i:i+3]
            face = cross(sub(points[b], points[a]), sub(points[c], points[a]))
            for j in (a, b, c):
                if not sum(x*y for x,y in zip(face, normals[j])) > 0:
                    raise ValueError(f'{character}: invalid normal at triangle {i//3}, vertex {j}')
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
            if name in self.hidden:
                node["scale"]=[.001]*3
            nodes.append(node)
            ibm.append((1,0,0,0,0,1,0,0,0,0,1,0,-x,-y,-z,1))
        nodes.append(dict(name=character,mesh=0,skin=0))
        attr=dict(POSITION=data(pos,bounds=True),NORMAL=data(norm),TEXCOORD_0=data(uv),JOINTS_0=data(ids,'B'),WEIGHTS_0=data([(1,0,0,0)]*len(pos)))
        primitive=dict(attributes=attr,indices=data([(i,) for i in indices],'H'),material=0)
        def chunk(tag,body):
            return struct.pack('>I',len(body))+tag+body+struct.pack('>I',zlib.crc32(tag+body))
        line=bytes(1)+b''.join(bytes.fromhex(c)*8 for c in colors.values())
        png=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',len(colors)*8,8,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(line*8))+chunk(b'IEND',b'')

        for name,duration in motions:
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
                pose(name,frame/48,key,turn,move)
            times=data([(duration*i/48,) for i in range(49)],bounds=True)
            samplers,channels=[],[]
            for (b,path),values in tracks.items():
                channels.append(dict(sampler=len(samplers),target=dict(node=list(bones).index(b),path=path)))
                samplers.append(dict(input=times,output=data(values)))
            clips.append(dict(name=name,channels=channels,samplers=samplers))
        doc=dict(asset=dict(version='2.0',generator='OniTaiji '+character),scene=0,scenes=[dict(nodes=[0,len(bones)])],nodes=nodes,
                 skins=[dict(joints=list(range(len(bones))),skeleton=0,inverseBindMatrices=data(ibm))],
                 meshes=[dict(name=character,primitives=[primitive])],animations=clips,materials=[dict(pbrMetallicRoughness=dict(baseColorTexture=dict(index=0),metallicFactor=0,roughnessFactor=.88))],
                 images=[dict(bufferView=view(png),mimeType='image/png')],textures=[dict(source=0,sampler=0)],samplers=[dict(magFilter=9728,minFilter=9728)],
                 bufferViews=views,accessors=acc,buffers=[dict(byteLength=len(buf))])
        js=json.dumps(doc,separators=(',',':')).encode()
        js+=b' '*(-len(js)%4)
        out=Path(__file__).resolve().parents[3]/'Game/OniTaiji/KitGear/Models/Field'/f'{character}.glb'
        out.write_bytes(struct.pack('<4sIII4s',b'glTF',2,28+len(js)+len(buf),len(js),b'JSON')+js+struct.pack('<I4s',len(buf),b'BIN\0')+buf)
        print(out,len(pos),len(indices)//3,len(bones))
