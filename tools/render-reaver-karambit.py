# Collection stills for the Reaver Karambit (aim-ui/collection/melee--<id>.webp, 1000x432, transparent).
# blender -b --factory-startup --python-exit-code 1 -P tools/render-reaver-karambit.py -- <Soulstealer2 export dir> <out dir> [roll_deg] [flip]
import bpy, sys, os, math
from mathutils import Vector, Matrix

argv = sys.argv[sys.argv.index('--') + 1:]
src, out = argv[0], argv[1]
roll = float(argv[2]) if len(argv) > 2 else 90.0  # 90: blade left, ring right, like the other stills
flip = len(argv) > 3 and argv[3] == 'flip'
os.makedirs(out, exist_ok=True)
os.makedirs(bpy.app.tempdir, exist_ok=True)

bpy.ops.wm.read_homefile(use_empty=True)
bpy.ops.import_scene.gltf(filepath=os.path.join(src, 'Models', 'EQ_Melee_Soulstealer2_Lv1_Skelmesh.glb'))
mesh = next(o for o in bpy.context.scene.objects if o.type == 'MESH')
for o in bpy.context.scene.objects:
    if o.type == 'ARMATURE':
        o.hide_render = True

# Frame along the thinnest axis of the skinned (evaluated) geometry.
ev = mesh.evaluated_get(bpy.context.evaluated_depsgraph_get())
pts = [ev.matrix_world @ v.co for v in ev.to_mesh().vertices]
lo = Vector([min(p[i] for p in pts) for i in range(3)])
hi = Vector([max(p[i] for p in pts) for i in range(3)])
size, center = hi - lo, (hi + lo) / 2
thin = min(range(3), key=lambda i: size[i])
print('bounds', tuple(lo), tuple(hi), 'thin axis', thin)
look = Vector([0, 0, 0]); look[thin] = -1 if flip else 1
cam_data = bpy.data.cameras.new('cam'); cam_data.type = 'ORTHO'
cam = bpy.data.objects.new('cam', cam_data); bpy.context.scene.collection.objects.link(cam)
cam.location = center - look * 2
up = Vector((0, 0, 1)) if thin != 2 else Vector((0, 1, 0))
cam.rotation_euler = look.to_track_quat('-Z', 'Y' if thin == 2 else 'Z').to_euler()
cam.rotation_euler.rotate(Matrix.Rotation(math.radians(roll), 3, look))
wide = sorted(size[i] for i in range(3) if i != thin)
# Existing stills fill ~57% of the width; keep the short side inside ~85% of the height too.
cam_data.ortho_scale = max(wide[1] / 0.58, wide[0] * 1000 / 432 / 0.85)
bpy.context.scene.camera = cam

sc = bpy.context.scene
sc.render.engine = 'CYCLES'
prefs = bpy.context.preferences.addons['cycles'].preferences
prefs.compute_device_type = 'OPTIX'; prefs.get_devices()
for d in prefs.devices: d.use = d.type == 'OPTIX'
sc.cycles.device = 'GPU'; sc.cycles.samples = 96
sc.render.film_transparent = True
sc.render.resolution_x, sc.render.resolution_y = 1000, 432
sc.view_settings.view_transform = 'Standard'
world = bpy.data.worlds.new('w'); sc.world = world; world.use_nodes = True
world.node_tree.nodes['Background'].inputs['Color'].default_value = (0.55, 0.57, 0.62, 1)
world.node_tree.nodes['Background'].inputs['Strength'].default_value = 0.9
for name, rot, energy in [('key', (50, 0, 40), 3.5), ('rim', (-60, 0, -140), 2.0)]:
    l = bpy.data.objects.new(name, bpy.data.lights.new(name, 'SUN'))
    l.data.energy = energy; l.rotation_euler = [math.radians(a) for a in rot]
    sc.collection.objects.link(l)

def material(prefix):
    m = bpy.data.materials.new(prefix); m.use_nodes = True
    n, L = m.node_tree.nodes, m.node_tree.links
    bsdf = n['Principled BSDF']
    def tex(tag, color):
        t = n.new('ShaderNodeTexImage')
        t.image = bpy.data.images.load(os.path.join(prefix + '_' + tag + '.png'))
        t.image.colorspace_settings.name = 'sRGB' if color else 'Non-Color'
        return t
    df, nm, mrs, aem = tex('DF', True), tex('NM', False), tex('MRS', False), tex('AEM', False)
    L.new(df.outputs['Color'], bsdf.inputs['Base Color'])
    sm = n.new('ShaderNodeSeparateColor'); L.new(mrs.outputs['Color'], sm.inputs[0])
    L.new(sm.outputs[0], bsdf.inputs['Metallic']); L.new(sm.outputs[1], bsdf.inputs['Roughness'])
    sa = n.new('ShaderNodeSeparateColor'); L.new(aem.outputs['Color'], sa.inputs[0])
    L.new(df.outputs['Color'], bsdf.inputs['Emission Color']); L.new(sa.outputs[1], bsdf.inputs['Emission Strength'])
    # DirectX normal map: flip green for Blender.
    sn = n.new('ShaderNodeSeparateColor'); L.new(nm.outputs['Color'], sn.inputs[0])
    inv = n.new('ShaderNodeMath'); inv.operation = 'SUBTRACT'; inv.inputs[0].default_value = 1
    L.new(sn.outputs[1], inv.inputs[1])
    cn = n.new('ShaderNodeCombineColor'); L.new(sn.outputs[0], cn.inputs[0]); L.new(inv.outputs[0], cn.inputs[1]); L.new(sn.outputs[2], cn.inputs[2])
    nmap = n.new('ShaderNodeNormalMap'); L.new(cn.outputs[0], nmap.inputs['Color']); L.new(nmap.outputs['Normal'], bsdf.inputs['Normal'])
    return m

variants = [('reaver-karambit', 'Materials/Melee_Soulstealer2'), ('reaver-karambit-red', 'Chromas/v1/Materials/Melee_Soulstealer2_v1'),
            ('reaver-karambit-black', 'Chromas/v2/Materials/Melee_Soulstealer2_v2'), ('reaver-karambit-white', 'Chromas/v3/Materials/Melee_Soulstealer2_v3'),
            ('reaver-karambit-lv1', 'Materials/Melee_Soulstealer2')]  # Level 1: same knife, no effects
for id_, rel in variants:
    mesh.data.materials.clear(); mesh.data.materials.append(material(os.path.join(src, rel)))
    sc.render.filepath = os.path.join(out, 'melee--' + id_ + '.png')
    bpy.ops.render.render(write_still=True)
    print('rendered', sc.render.filepath)
