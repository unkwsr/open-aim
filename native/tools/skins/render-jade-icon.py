"""Render the locally exported Jade Sword for the collection screen."""

import os
from pathlib import Path
import sys

import bpy
from mathutils import Matrix, Vector

root = Path(__file__).resolve().parents[2]
assets = Path(os.environ.get("AIMVAL_ASSETS", root / "assets-local"))
model = assets / "_work/champions-2024-jade/sword.glb"
output = Path(sys.argv[sys.argv.index("--") + 1]).resolve()
assert model.is_file(), model
bpy.context.window.scene = bpy.data.scenes.new("Jade collection icon")
bpy.ops.import_scene.gltf(filepath=str(model))
objects = [obj for obj in bpy.context.scene.objects if obj.type == "MESH"]
assert objects
# The exported blade runs along Z. Turn it horizontally for the collection card.
turn = Matrix(((0, 0, 1, 0), (0, 1, 0, 0), (-1, 0, 0, 0), (0, 0, 0, 1)))
for obj in objects:
    obj.matrix_world = turn @ obj.matrix_world
bpy.context.view_layer.update()
corners = [obj.matrix_world @ Vector(corner) for obj in objects for corner in obj.bound_box]
minimum = Vector(tuple(min(p[i] for p in corners) for i in range(3)))
maximum = Vector(tuple(max(p[i] for p in corners) for i in range(3)))
center = (minimum + maximum) / 2
width, height = maximum.x - minimum.x, maximum.z - minimum.z
assert width > 0 and height > 0
scene = bpy.context.scene
scene.use_nodes = False
scene.render.use_sequencer = False
scene.render.engine = "BLENDER_EEVEE"
scene.render.resolution_x = 1200
scene.render.resolution_y = 520
scene.render.resolution_percentage = 100
scene.render.use_border = False
scene.render.use_crop_to_border = False
scene.render.film_transparent = True
scene.render.image_settings.file_format = "PNG"
scene.render.image_settings.color_mode = "RGBA"
camera_data = bpy.data.cameras.new("Collection camera")
camera = bpy.data.objects.new("Collection camera", camera_data)
scene.collection.objects.link(camera)
camera.location = center + Vector((0, -max(width, height) * 3, 0))
camera.rotation_euler = (center - camera.location).to_track_quat("-Z", "Y").to_euler()
camera_data.type = "ORTHO"
camera_data.ortho_scale = max(width, height * 1200 / 520) / .92
print("Icon bounds", minimum[:], maximum[:], "ortho", camera_data.ortho_scale)
scene.camera = camera
light_data = bpy.data.lights.new("Key", "AREA")
light_data.energy = 800
light_data.shape = "DISK"
light_data.size = max(width, height) * 2
light = bpy.data.objects.new("Key", light_data)
scene.collection.objects.link(light)
light.location = center + Vector((-width, -width * 2, width))
light.rotation_euler = (center - light.location).to_track_quat("-Z", "Y").to_euler()
scene.world = bpy.data.worlds.new("Collection world")
scene.world.color = (.35, .35, .35)
output.parent.mkdir(parents=True, exist_ok=True)
scene.render.filepath = str(output)
bpy.ops.render.render(write_still=True)
assert output.is_file()
