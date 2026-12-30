"""第一幕の桃に、果皮の曲面に沿った黒い印を描く。blender -b -P doc/onitaiji/art/build_river_peach.py"""
from math import cos, sin, pi
from pathlib import Path
import bpy
from mathutils.bvhtree import BVHTree

objects = Path(__file__).resolve().parents[3] / 'Game/OniTaiji/KitGear/Objects'
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=str(objects / 'Peach.glb'))
fruit = bpy.context.selected_objects[0]
# 回転の中心を果実の中央へ。Blender の +Y がゲーム内の岸側。
for v in fruit.data.vertices:
    v.co.z -= .57
fruit.data.update()
surface = BVHTree.FromObject(fruit, bpy.context.evaluated_depsgraph_get())
verts, faces = [], []

def point(x, z):
    p, normal, _, _ = surface.ray_cast((x, 1, z), (0, -1, 0))
    if p is None:
        raise ValueError('印が果皮の外にあります')
    verts.append(p + .006 * normal)
    return len(verts)-1

def stroke(angle, turn, radius, width, count):
    # 外周と内周を小刻みに投影し、果実の割れ目もなぞる。
    for i in range(count+1):
        t = i/count
        a = angle + turn*t
        r, w = radius(t), width(t)
        for k in range(6):
            d = r + w*(k/5-.5)
            j = point(d*cos(a), .105+d*sin(a))
            if i and k:
                faces.append((j-7, j-1, j, j-6))

# 欠けた墨の輪と三つの渦。中央は菱形に抜く。
for i in range(3):
    a = pi/2+i*2*pi/3
    stroke(a, 1.98, lambda t: .261-.034*t, lambda t: .009+.054*(1-t), 44)
    stroke(a+.23, 2.81, lambda t: .052+.17*t, lambda t: .005+.093*sin(t*pi)**1.3, 54)
    stroke(a-.03, .29, lambda t: .264+.112*t, lambda t: .002+.061*(1-t), 16)

mesh = bpy.data.meshes.new('黒い印')
mesh.from_pydata(verts, [], faces)
mesh.update()
assert all(f.normal.y > 0 for f in mesh.polygons)
ink = bpy.data.materials.new('墨')
ink.diffuse_color = (.006,.003,.011,1)
ink.roughness = 1
ink.use_nodes = True
shader = ink.node_tree.nodes.get("Principled BSDF")
shader.inputs["Base Color"].default_value = ink.diffuse_color
shader.inputs["Roughness"].default_value = 1
mesh.materials.append(ink)
mark = bpy.data.objects.new('Seal', mesh)
bpy.context.collection.objects.link(mark)
mark.select_set(True)
bpy.context.view_layer.objects.active = fruit
bpy.ops.object.join()
fruit.name = 'RiverPeach'
bpy.ops.export_scene.gltf(filepath=str(objects / 'RiverPeach.glb'), export_format='GLB',
                          use_selection=True, export_animations=False)
