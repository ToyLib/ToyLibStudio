"""村と清流に共通の Blender 形状・色・GLB 出力。"""
import bpy, bmesh, random, math
from mathutils import Vector, Matrix
from pathlib import Path

root=Path(__file__).resolve().parents[3]/'Game/OniTaiji/KitGear'
bpy.ops.wm.read_factory_settings(use_empty=True)
rng=random.Random(720)
colors=dict(grass='9aa759',field='b0c66c',moss='739844',path='dbb678',sand='edce91',
    bark='70513c',reed='ae844d',persimmon='db6b29',stone='858172',granite='b3afa1',charcoal='3c3940',cedar='513929',beam='856044',oak='bb8d59',
    plaster='ffe7b2',straw='bf9457',wheat='dcb578',thatch='886138',blue='354966',dust='c6a96a',
    paper='ffe8b8',gold='ffc560',pine='2f6046',leaf='508449',lime='729f45',
    pink='f4889e',petal='ffbbbf',haze='84927b',peak='ada98a',water='4a9dba',
    shallow='69c3bf',deep='2b7189',foam='d4f4ea',slate='546272',mist='8395ac',gravel='c7b798')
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
    place(c,bmesh.ops.create_icosphere(bm,subdivisions=level,radius=1)['verts'],(x,y,z),(w,d,h),Matrix.Rotation(rng.random()*math.pi,4,'Z'))

def pole(c,a,b,r,top=None,n=8):
    v=Vector((b[0]-a[0],b[2]-a[2],b[1]-a[1]))
    verts=bmesh.ops.create_cone(bm,cap_ends=True,cap_tris=False,segments=n,radius1=r,radius2=top if top!=None else r,depth=v.length)['verts']
    place(c,verts,[(x+y)/2 for x,y in zip(a,b)],(1,1,1),v.to_track_quat('Z','Y').to_matrix().to_4x4())

def save(name,folder='Objects'):
    smooth_parts = name in {'Farmhouse', 'VillageShop', 'PeachShrine', 'Well', 'StoneLantern',
                            'PeachTree', 'VillageTree', 'OathStele'}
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
    if smooth_parts or name == 'VillageView' or name.startswith(('River', 'Coast')):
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
