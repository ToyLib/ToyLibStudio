"""村の地形・建物・小物を再生成。リポジトリ直下で blender -b -P doc/onitaiji/art/build_village.py"""
import bpy, bmesh, random, math, json
from mathutils import Vector, Matrix
from math import cos, sin, pi
from pathlib import Path

root=Path(__file__).resolve().parents[3]/'Game/OniTaiji/KitGear'
bpy.ops.wm.read_factory_settings(use_empty=True)
rng=random.Random(720)
colors=dict(grass='91b259',field='b0c66c',moss='739844',path='dbb678',sand='edce91',
    stone='818380',granite='b3afa1',charcoal='3c3940',cedar='663c29',beam='935434',oak='bf7944',
    plaster='ffe7b2',straw='b0783e',wheat='d9a956',thatch='87502e',blue='354966',tile='53627d',
    paper='ffce77',red='c5452a',gold='ffc560',pine='2f6046',leaf='508449',lime='729f45',
    rose='bd5266',pink='f4889e',petal='ffbbbf',haze='699a8e',peak='91b2aa',water='4a9dba')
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

def roof(y,w,d,rise,tiles=False):
    length=math.hypot(d/2,rise)
    for s in [-1,1]:
        slope=-s*math.atan2(rise,d/2)
        box('charcoal' if tiles else 'thatch',0,y+rise/2,s*d/4,w,.44,length,slope)
        box('blue' if tiles else 'straw',0,y+rise/2+.23,s*d/4,w+.06,.28,length,slope)
        for i in range(int(w*2)):
            x=-w/2+.25+.5*i
            pole('tile' if tiles else ('wheat' if i%3 else 'straw'),(x,y+.32,s*d/2),(x,y+rise+.41,0),.113 if tiles else .19)
        box('cedar',0,y,s*d/2,w,.25,.24)
    box('charcoal' if tiles else 'cedar',0,y+rise+.47,0,w+.28,.38,.5)

def home(tiles):
    box('stone',0,.28,0,8,.56,6)
    box('plaster',0,2.18,0,7.85,3.32,5.75)
    for s in [-1,1]:
        for x in [-3.91,-1.17,1.17,3.91]:
            box('cedar',x,2.19,s*2.94,.26,3.56,.26)
        for y in [.62,1.03,3.44,3.82]:
            box('beam',0,y,s*2.95,8.13,.16,.14)
        for z in [-2.1,0,2.1]:
            box('cedar',s*3.95,2.17,z,.2,3.45,.19)
        for y in [.62,1.03,3.44]:
            box('beam',s*3.96,y,0,.16,.15,6.1)
        for z in [-2.98,2.98]:
            box('paper',s*2.53,2.19,z,2.14,1.73,.11)
            for j in range(6):
                box('cedar',s*2.53+(j-2.5)*.398,2.19,z*1.023,.066,1.86,.065)
            for j in range(4):
                box('cedar',s*2.53,1.34+j*.564,z*1.023,2.12,.07,.065)
    box('cedar',0,1.94,2.98,2.27,3,.15)
    for i in range(10):
        box('beam',-.963+i*.214,1.92,3.084,.118,2.75,.067)
    for i in range(4):
        box('red' if tiles else 'blue',(i-1.5)*.53,2.96,3.18,.49,1.01,.07)
    box('oak',0,.42,3.34,7.99,.25,1.11)
    box('stone',0,.15,4,2.83,.3,.71)
    for j in range(8):
        box('cedar',0,3.93+j*.31,0,7.9,.32,5.69-j*.69)
    roof(3.86,9.7,8.45,2.68,tiles)
    for s in [-1,1]:
        pole('cedar',(s*3.45,3.1,3.48),(s*3.45,4.28,3.48),.055)
        rock('red',s*3.45,3,3.48,.31,.47,.31,2)
        for y in [2.62,3.38]:
            box('charcoal',s*3.45,y,3.48,.41,.105,.41)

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
    box('red',s*1.58,2.46,1.2,.27,2.89,.24)
    box('beam',s*.64,2.16,1.19,1.16,2.12,.13)
    for j in range(5):
        box('cedar',s*(.18+j*.219),2.16,1.28,.061,2.07,.07)
    box('red',0,3.49,s*1.23,4.16,.25,.33)
    box('red',s*1.61,2.46,-1.16,.27,2.89,.24)
roof(3.67,5.01,3.91,1.23,True)
flower(0,2.38,1.41,.58)
for i in range(15):
    x=(i-7)*.228
    rock('wheat',x,3.01+.14*x*x,1.55,.178,.113,.111)
for i in [-1,0,1]:
    box('plaster',i*.974,2.845+.13*i*i,1.56,.129,.365,.049)
save('PeachShrine')
for y,w,h in [(.21,1.24,.42),(.49,.92,.16),(1.07,.48,1.08),(1.66,1.11,.2),(2.39,1.32,.19),(2.565,.91,.18)]:
    box('stone',0,y,0,w,h,w)
box('paper',0,2,0,.71,.61,.71)
for x in [-.36,.36]:
    for z in [-.36,.36]:
        box('charcoal',x,2,z,.091,.65,.091)
rock('stone',0,2.78,0,.21,.24,.21)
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
save('VillageView')
