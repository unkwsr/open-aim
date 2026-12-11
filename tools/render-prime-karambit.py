# Collection stills for the Prime//2.0 Karambit (aim-ui/collection/melee--<id>.webp, 1000x432, transparent).
# blender -b --factory-startup --python-exit-code 1 -P tools/render-prime-karambit.py -- <HypeBeast2/1P export dir> <out dir> [roll_deg] [flip]
# Both levels share the knife, so one render is written for prime-karambit and prime-karambit-lv1.
import bpy, sys, os, math, shutil
from mathutils import Vector, Matrix

argv = sys.argv[sys.argv.index('--') + 1:]
src, out = argv[0], argv[1]
roll = float(argv[2]) if len(argv) > 2 else 90.0
flip = len(argv) > 3 and argv[3] == 'flip'
os.makedirs(out, exist_ok=True)
os.makedirs(bpy.app.tempdir, exist_ok=True)

bpy.ops.wm.read_homefile(use_empty=True)
bpy.ops.import_scene.gltf(filepath=os.path.join(src, 'Models', 'EQ_Melee_HypeBeast2_Skelmesh.glb'))
mesh = next(o for o in bpy.context.scene.objects if o.type == 'MESH')
for o in bpy.context.scene.objects:
    if o.type == 'ARMATURE':
        o.hide_render = True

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
cam.rotation_euler = look.to_track_quat('-Z', 'Y' if thin == 2 else 'Z').to_euler()
cam.rotation_euler.rotate(Matrix.Rotation(math.radians(roll), 3, look))
wide = sorted(size[i] for i in range(3) if i != thin)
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

def textured(prefix):
    m = bpy.data.materials.new('knife'); m.use_nodes = True
    n, L = m.node_tree.nodes, m.node_tree.links
    bsdf = n['Principled BSDF']
    def tex(tag, color):
        t = n.new('ShaderNodeTexImage')
        t.image = bpy.data.images.load(prefix + '_' + tag + '.png')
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

def glow():
    # Melee_HypeBeast2_Emissive: Emissive Color 2961FF, translucent
    m = bpy.data.materials.new('glow'); m.use_nodes = True
    bsdf = m.node_tree.nodes['Principled BSDF']
    bsdf.inputs['Base Color'].default_value = (0.023, 0.119, 1, 1)
    bsdf.inputs['Emission Color'].default_value = (0.023, 0.119, 1, 1)
    bsdf.inputs['Emission Strength'].default_value = 6
    bsdf.inputs['Alpha'].default_value = 0.7
    return m

slots = {s.material.name: i for i, s in enumerate(mesh.material_slots)}
print('slots', slots)
mesh.material_slots[slots['EQ_Melee_Hypebeast2_MI']].material = textured(os.path.join(src, 'Materials', 'Melee_Hypebeast2'))
mesh.material_slots[slots['Melee_HypeBeast2_Emissive']].material = glow()
sc.render.filepath = os.path.join(out, 'melee--prime-karambit.png')
bpy.ops.render.render(write_still=True)
shutil.copyfile(sc.render.filepath, os.path.join(out, 'melee--prime-karambit-lv1.png'))
print('rendered', sc.render.filepath)
