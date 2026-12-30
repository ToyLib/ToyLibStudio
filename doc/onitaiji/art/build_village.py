"""村の地形・建物・小物を再生成。リポジトリ直下で blender -b -P doc/onitaiji/art/build_village.py"""
import bpy, bmesh, random, math, json
from mathutils import Vector, Matrix
from math import cos, sin, pi
from pathlib import Path

root=Path(__file__).resolve().parents[3]/'Game/OniTaiji/KitGear'
bpy.ops.wm.read_factory_settings(use_empty=True)
rng=random.Random(720)
colors=dict(grass='9aa759',field='b0c66c',moss='739844',path='dbb678',sand='edce91',
    bark='70513c',reed='ae844d',persimmon='db6b29',stone='858172',granite='b3afa1',charcoal='3c3940',cedar='513929',beam='856044',oak='bb8d59',
    plaster='ffe7b2',straw='bf9457',wheat='dcb578',thatch='886138',blue='354966',dust='c6a96a',
    paper='ffe8b8',gold='ffc560',pine='2f6046',leaf='508449',lime='729f45',
    pink='f4889e',petal='ffbbbf',haze='84927b',peak='ada98a',water='4a9dba')
materials=[]
for key,h in colors.items():
    mat=bpy.data.materials.new(key)
    mat.diffuse_color=tuple((v/255.)**2.2 for v in bytes.fromhex(h))+(1,)
    mat.use_nodes=True
    shader=mat.node_tree.nodes.get('Principled BSDF')
    shader.inputs['Base Color'].default_value=mat.diffuse_color
    shader.inputs['Metallic'].default_value=0
    shader.inputs['Roughness'].default_value=1
    mat.metallic=0
    mat.roughness=1
    materials.append(mat)
bm=bmesh.new()

# 座標はゲームと同じ X・高さ・Z の順。
def place(c,verts,p,size,rot=None):
    m=Matrix.Translation(Vector((p[0],p[2],p[1]))) @ (rot or Matrix.Identity(4)) @ Matrix.Diagonal((*size,1))
    for v in verts:
        v.co=m@v.co
        for f in v.link_faces:
            f.material_index=list(colors).index(c)

def box(c,x,y,z,w,h,d,tilt=0):
    place(c,bmesh.ops.create_cube(bm,size=1)['verts'],(x,y,z),(w,d,h),Matrix.Rotation(tilt,4,'X'))

def rock(c,x,y,z,w,h,d,level=1):
    place(c,bmesh.ops.create_icosphere(bm,subdivisions=level,radius=1)['verts'],(x,y,z),(w,d,h),Matrix.Rotation(rng.random()*pi,4,'Z'))

def pole(c,a,b,r,top=None,n=8):
    v=Vector((b[0]-a[0],b[2]-a[2],b[1]-a[1]))
    verts=bmesh.ops.create_cone(bm,cap_ends=True,cap_tris=False,segments=n,radius1=r,radius2=top if top!=None else r,depth=v.length)['verts']
    place(c,verts,[(x+y)/2 for x,y in zip(a,b)],(1,1,1),v.to_track_quat('Z','Y').to_matrix().to_4x4())

def save(name,folder='Objects'):
    smooth_parts = name in {'Farmhouse', 'VillageShop', 'PeachShrine', 'Well', 'StoneLantern',
                            'PeachTree', 'VillageTree'}
    if smooth_parts:
        # 部材はそれぞれ閉じた立体。壁や梁、丸太の切り口は角を残し、曲面だけを補間する。
        bm.normal_update()
        for face in bm.faces:
            face.smooth = True
        for edge in bm.edges:
            edge.smooth = edge.is_manifold and edge.calc_face_angle() < math.radians(55)
    elif name == 'VillageView':
        # 遠景では生垣の葉だけを滑らかにし、山や石畳の面は残す。
        foliage = {list(colors).index(c) for c in ('pine', 'leaf')}
        for face in bm.faces:
            face.smooth = face.material_index in foliage
    mesh=bpy.data.meshes.new(name)
    bm.to_mesh(mesh)
    bm.clear()
    if smooth_parts or name == 'VillageView':
        mesh.update()
        # 書き出す各コーナーの法線が単位長で、面の表側を向いていることを確認する。
        normals = mesh.corner_normals
        for face in mesh.polygons:
            for i in face.loop_indices:
                normal = normals[i].vector
                if not (abs(normal.length - 1) < 1e-5 and normal.dot(face.normal) > 0):
                    raise ValueError(f'{name}: invalid normal at face {face.index}, corner {i}')
    for m in materials:
        mesh.materials.append(m)
    obj=bpy.data.objects.new(name,mesh)
    bpy.context.collection.objects.link(obj)
    obj.select_set(True)
    bpy.context.view_layer.objects.active=obj
    bpy.ops.export_scene.gltf(filepath=str(root/folder/(name+'.glb')),export_format='GLB',use_selection=True,export_animations=False)
    obj.select_set(False)
    bpy.data.objects.remove(obj,do_unlink=True)

def flower(x,y,z,r):
    for j in range(5):
        a=j*2*pi/5
        rock('gold',x+.59*r*sin(a),y+.59*r*cos(a),z,.45*r,.45*r,.13*r,2)
    rock('straw',x,y,z+.1*r,.23*r,.23*r,.12*r)

# 四方に葺き下ろし、軒の切り口、茅、棟包みを別々の面にする。
def hip(y,w,d,rise,cap,shop=False):
    rings=[]
    for width,depth,height in [(w-.28,d-.28,y-.24),(w,d,y+.16),
                               (w-.24,d-.24,y+.34),(cap,.52,y+rise)]:
        rings.append([bm.verts.new((sx*width/2,sz*depth/2,height))
                      for sx,sz in [(-1,-1),(1,-1),(1,1),(-1,1)]])
    def panel(vertices,color):
        bm.faces.new(vertices).material_index=list(colors).index(color)
    panel(rings[0][::-1],'cedar')
    for a,b,c in zip(rings,rings[1:],['thatch','straw','reed' if shop else 'straw']):
        for i in range(4):
            panel([a[i-1],a[i],b[i],b[i-1]],c)
    panel(rings[-1],'thatch')
    # 屋根面に沿って長さの違う細い茅の束を散らす。
    reeds=random.Random(328)
    for i in range(4):
        for j in range(40):
            f=(j+.5)/40
            a,b=[r[i-1].co.lerp(r[i].co,f) for r in rings[-2:]]
            start=reeds.uniform(0,.76)
            end=min(.99,start+reeds.uniform(.09,.44))
            def point(t):
                v=a.lerp(b,t)
                return (v.x,v.z-.006,v.y)
            pole(reeds.choice(['wheat','reed','thatch']),point(start),point(end),.022,.009,4)
    box('thatch',0,y+rise+.06,0,cap+.36,.29,.69)
    pole('straw',(-cap/2-.14,y+rise+.22,0),(cap/2+.14,y+rise+.22,0),.23)
    for j in range(7):
        x=(j-3)*cap/6
        for s in [-1,1]:
            pole('cedar',(x,y+rise+.45,0),(x,y+rise-.11,s*.48),.045)

def roof(y,w,d,rise):
    # 板葺きの切妻。棟と押縁に木の色を残す。
    for s in [-1,1]:
        slope=-s*math.atan2(rise,d/2)
        length=math.hypot(d/2,rise)
        box('cedar',0,y+rise/2,s*d/4,w,.23,length,slope)
        box('bark',0,y+rise/2+.14,s*d/4,w+.04,.12,length,slope)
        for x in [-w*.47,0,w*.47]:
            box('beam',x,y+rise/2+.22,s*d/4,.11,.08,length,slope)
        box('beam',0,y,s*d/2,w,.19,.16)
    box('cedar',0,y+rise+.25,0,w+.16,.25,.39)

def home(shop):
    box('stone',0,.21,0,7.84,.42,5.78)
    box('plaster',0,1.95,0,7.76,3.08,5.62)
    for s in [-1,1]:
        for x in [-3.85,-1.16,1.16,3.85]:
            box('cedar',x,1.96,s*2.87,.22,3.24,.21)
        for y in [.48,1.12,2.92,3.36]:
            box('cedar',0,y,s*2.88,8,.15,.15)
        for z in [-1.46,0,1.46]:
            box('cedar',s*3.9,1.91,z,.16,3.15,.16)
        for y in [.48,1.12,2.92,3.36]:
            box('cedar',s*3.92,y,0,.16,.15,5.82)
        for i in range(4):
            box('beam' if i%2 else 'bark',s*3.91,.55+i*.17,0,.09,.16,5.68)
        # 障子と腰板
        for z in [-2.88,2.88]:
            box('paper',s*2.49,2,z,2.32,1.72,.09)
            for j in range(7):
                box('cedar',s*2.49+(j-3)*.38,2,z*1.025,.052,1.77,.055)
            for j in range(1,5):
                box('beam',s*2.49,1.1+j*.36,z*1.025,2.32,.041,.043)
            box('beam',s*2.49,.81,z,2.41,.52,.1)
        box('cedar',s*3.8,1.94,3.61,.16,3.37,.16)
        box('cedar',0,3.37,s*3.61,8.56,.22,.21)
    box('cedar',0,1.7,2.87,2.24,2.43,.14)
    for i in range(12):
        box('beam' if i%2 else 'bark',(i-5.5)*.178,1.69,2.97,.158,2.29,.08)
    for j in range(4):
        box('oak',0,.46,3.02+.26*j,7.98,.15,.25)
    for x in [-3.8,-1.17,1.17,3.8]:
        box('cedar',x,.21,3.63,.22,.42,.22)
    box('stone',0,.13,4,2.4,.26,.75)
    for j in range(15):
        box('beam',(j-7)*.59,3.49,0,.112,.14,8.16)
    hip(3.62,9.7,8.45,2.53 if shop else 3.14,5.4 if shop else 4.65,shop)
    if shop:
        pole('oak',(-1.42,2.98,3.23),(1.42,2.98,3.23),.047)
        for i in range(4):
            x=(i-1.5)*.59
            box('blue',x,2.49,3.23,.56,.96,.05)
            box('plaster',x,2.11,3.26,.56,.04,.018)
        flower(-.3,2.56,3.27,.21)
        flower(.3,2.56,3.27,.21)
    else:
        # 軒先の干し柿と、妻側の薪積み。
        for i in range(6):
            x=1.56+i*.34
            pole('wheat',(x,3.38,3.58),(x,2.4,3.58),.013)
            for j in range(3+i%2):
                rock('persimmon',x,3.06-j*.22,3.58,.104,.119,.106)
        for j in range(4):
            for i in range(6-j):
                x=-3.44+i*.28+j*.14
                y=.68+.24*j
                pole('cedar',(x,y,3.08),(x,y,3.78),.139)
                pole('oak',(x,y,3.78),(x,y,3.8),.104)

box('grass',0,-.25,0,52,.5,54)
save('Village','Terrain')
home(False)
save('Farmhouse')
home(True)
save('VillageShop')
for i in range(3):
    box('stone' if i%2==0 else 'granite',0,.19+.35*i,0,4.9-.51*i,.38,3.88-.44*i)
box('cedar',0,2.34,0,3.23,2.66,2.32)
for s in [-1,1]:
    box('cedar',s*1.58,2.46,1.2,.27,2.89,.24)
    box('beam',s*.64,2.16,1.19,1.16,2.12,.13)
    for j in range(5):
        box('cedar',s*(.18+j*.219),2.16,1.28,.061,2.07,.07)
    box('cedar',0,3.49,s*1.23,4.16,.25,.33)
    box('cedar',s*1.61,2.46,-1.16,.27,2.89,.24)
roof(3.67,5.01,3.91,1.23)
flower(0,2.38,1.41,.58)
for i in range(15):
    x=(i-7)*.228
    rock('wheat',x,3.01+.14*x*x,1.55,.178,.113,.111)
for i in [-1,0,1]:
    # 注連縄から垂れる紙垂。
    for j in range(4):
        box('plaster',i*.974+.073*(j%2),2.97+.13*i*i-j*.113,1.61,.14,.119,.033)
save('PeachShrine')
for y,w,h in [(.21,1.24,.42),(.49,.92,.16),(1.07,.48,1.08),(1.66,1.11,.2),(2.39,1.32,.19),(2.565,.91,.18)]:
    box('stone',0,y,0,w,h,w)
box('paper',0,2,0,.71,.61,.71)
for x in [-.36,.36]:
    for z in [-.36,.36]:
        box('charcoal',x,2,z,.091,.65,.091)
pole('stone',(0,2.47,0),(0,2.76,0),.77,.24,8)
rock('stone',0,2.86,0,.17,.21,.17)
save('StoneLantern')
for j in range(12):
    a=j*pi/6
    pole('granite' if j%2 else 'stone',(1.13*cos(a),0,1.13*sin(a)),(1.13*cos(a),1.18,1.13*sin(a)),.39,n=6)
pole('water',(0,.78,0),(0,.81,0),1)
for x in [-1.19,1.19]:
    box('cedar',x,1.75,0,.23,3.5,.23)
pole('oak',(-1.48,2.65,0),(1.48,2.65,0),.137)
pole('wheat',(.22,2.69,.13),(.22,1,.13),.041)
roof(3.25,3.92,2.71,.84)
save('Well')
for pink in [False,True]:
    pole('cedar',(0,0,0),(.13,3.55,0),.455,.272)
    for i in range(7):
        a=i*pi*2/7
        x,z=1.98*cos(a),1.98*sin(a)
        y=4.32+rng.uniform(-.48,.63)
        pole('cedar',(.1,2.4+i*.12,0),(x,y,z),.215,.092)
        rock('pink' if pink else 'leaf',x,y,z,1.91,1.48,1.76,2)
        rock('petal' if pink else 'lime',x,y+.72,z,1.52,1.17,1.38,2)
    rock('petal' if pink else 'lime',0,6.14,0,2.53,1.74,2.45,2)
    save('PeachTree' if pink else 'VillageTree')

# 道と遠景は当たり判定を持たない一枚の景観にまとめる。
box('path',0,.006,3,5.7,.01,48)
box('path',0,.009,4,34,.011,4.72)
for x in [-10,10]:
    box('path',x,.012,-1,3.8,.012,10)
for x,z in [(0,4),(0,-17),(0,19)]:
    pole('path',(x,0,z),(x,.021,z),5.48,n=24)
for j in range(590):
    x,z=rng.uniform(-25,25),rng.uniform(-26,26)
    if abs(x)<2.8 or (abs(z-4)<2.38 and abs(x)<17):
        rock('sand',x,.028,z,.12,.014,.1)
    else:
        rock(rng.choice(['field','moss']),x,.025,z,.176,.106,.14)
for j in range(24):
    a=j*pi/12
    x,z=65*cos(a),65*sin(a)
    rock('haze' if j%2 else 'peak',x,-4,z,27,rng.uniform(15,35),23,2)
box('moss',0,-.69,0,132,.55,132)
for s in [-1,1]:
    for j in range(31):
        for x,z in [(s*26,j*1.8-27),(j*1.73-26,s*27)]:
            rock('pine',x,-.14,z,2.35,2.66,2.44)
            rock('leaf',x,1,z,1.93,1.97,2.12)
    for x in [s*5.4,s*20]:
        for j in range(5):
            box('oak',x,.64,-13.8+j*1.55,.155,1.31,.155)
        for y in [.42,.98]:
            box('beam',x,y,-10.7,.117,.133,6.44)
for j in range(11):
    box('stone' if j%2 else 'granite',0,.046,-16.9+j*1.25,3.13,.066,1.08)
# 踏み固めた道の縁を崩し、ところどころに薄の穂を残す。
for side in [-1,1]:
    for j in range(71):
        z=-23+j*.69
        if abs(z-4)<2.8 or abs(z-19)<4.7 or abs(z+17)<4.7:
            continue
        x=side*rng.uniform(2.55,2.89)
        rock('dust',x,.011,z,rng.uniform(.28,.69),.016,.86)
        if j%3==0:
            for k in range(5):
                dx=rng.uniform(-.32,.32)
                h=rng.uniform(.24,.64)
                base=x+side*.67
                pole('moss',(base,0,z),(base+dx,h,z+.1),.062,.004,4)
                if k<2:
                    pole('wheat',(base+dx,h,z+.1),(base+dx*1.4,h+.21,z+.11),.041,.009,5)
    for j in range(12):
        x=side*(3.4+j*1.11)
        rock('dust',x,.01,6.26,.88,.018,rng.uniform(.17,.6))
        rock('dust',x,.01,1.71,.88,.018,rng.uniform(.17,.6))
# 村境の向こうに、尾根の裾に沿う杉林を重ねる。
for i in range(98):
    a=(i+rng.random())*2*pi/98
    r=rng.uniform(30,39)/max(abs(cos(a)),abs(sin(a)))
    x,z=r*cos(a),r*sin(a)
    h=rng.uniform(6,14)
    pole('cedar',(x,-1,z),(x,h*.68,z),.28,.12)
    for j in range(3):
        pole('pine' if j<2 else 'leaf',(x,h*(.19+.21*j),z),
             (x,h*(.64+.18*j),z),h*(.23-.044*j),.025,7)
save('VillageView')
