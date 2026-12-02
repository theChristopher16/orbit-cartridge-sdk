"""Build and photograph the same spacecraft mesh that the cartridge renderer uses."""
import json
from pathlib import Path
import sys
import bpy
from mathutils import Vector

output = Path(sys.argv[sys.argv.index("--") + 1])
output.mkdir(parents=True, exist_ok=True)
spec = json.loads(Path(__file__).with_name("craft.json").read_text())

bpy.ops.object.select_all(action="SELECT")
bpy.ops.object.delete(use_global=False)
scene = bpy.context.scene
scene.render.engine = "BLENDER_EEVEE"
scene.render.resolution_x = 1160
scene.render.resolution_y = 760
scene.render.resolution_percentage = 100
scene.view_settings.view_transform = "AgX"
scene.world.use_nodes = True
scene.world.node_tree.nodes["Background"].inputs[0].default_value = (0.055, 0.095, 0.22, 1)
scene.world.node_tree.nodes["Background"].inputs[1].default_value = 0.38

def material(name, hex_color, metal=0.0, emit=0.0):
    raw = [int(hex_color[i:i+2], 16) / 255 for i in (1, 3, 5)]
    rgba = [x / 12.92 if x <= .04045 else ((x+.055)/1.055)**2.4 for x in raw] + [1]
    result = bpy.data.materials.new(name)
    result.diffuse_color = rgba
    result.use_nodes = True
    p = result.node_tree.nodes["Principled BSDF"]
    p.inputs["Base Color"].default_value = rgba
    p.inputs["Roughness"].default_value = .32
    p.inputs["Metallic"].default_value = metal
    p.inputs["Emission Color"].default_value = rgba
    p.inputs["Emission Strength"].default_value = emit
    return result

palette = [material(name, color, .3, 2.0 if i in (5, 7) else 0) for i,(name,color) in enumerate(zip(
    ("Ceramic ivory", "Brushed titanium", "Anodized indigo", "Vermilion", "Canopy glass",
     "Engine emission", "Recesses", "Guidance emission"), spec["colors"]))]
for part in spec["components"]:
    # Truly flat decals receive a tiny lift for the offline render.
    flat = len({p[2] for p in part["points"]}) == 1
    points = [(x / 15, y / 15, z / 15 + (0.003 if flat else 0)) for x,y,z in part["points"]]
    polygons = [(face, index) for face,index in part["faces"] if not flat or all(n >= len(points)//2 for n in face)]
    mesh = bpy.data.meshes.new(part["name"])
    mesh.from_pydata(points, [], [face for face,_ in polygons])
    mesh.update()
    obj = bpy.data.objects.new(part["name"], mesh)
    scene.collection.objects.link(obj)
    for mat in palette:
        mesh.materials.append(mat)
    for face, (_, i) in zip(mesh.polygons, polygons):
        face.material_index = i
    if not flat:
        bevel = obj.modifiers.new("Machined edges", "BEVEL")
        bevel.width = .035
        bevel.segments = 2
        obj.modifiers.new("Face normals", "WEIGHTED_NORMAL")

bpy.ops.mesh.primitive_plane_add(size=200, location=(0,0,-.26))
bpy.context.object.data.materials.append(material("Runway", "#242f54", .25))

def aim(obj, point):
    obj.rotation_euler = (Vector(point)-obj.location).to_track_quat("-Z","Y").to_euler()

for name, location, color, power, size in [
    ("Warm key",(-4,-6,8),(1,.78,.60),1800,6),("Cool rim",(5,4,7),(.30,.65,1),2400,5),
    ("Engine bounce",(0,-5,1),(1,.22,.09),110,2)]:
    data = bpy.data.lights.new(name,"AREA")
    data.energy, data.color, data.shape, data.size = power, color, "DISK", size
    obj = bpy.data.objects.new(name,data)
    scene.collection.objects.link(obj)
    obj.location = location
    aim(obj,(0,0,.1))

camera = bpy.data.objects.new("Product camera", bpy.data.cameras.new("Product camera"))
scene.collection.objects.link(camera)
camera.data.type = "ORTHO"
camera.data.ortho_scale = 7.8
scene.camera = camera
for label, location in (("rear", (6,-9,7)), ("front",(-6,9,8))):
    camera.location = location
    aim(camera,(0,.12,.1))
    scene.render.filepath = str(output / f"apogee-craft-{label}.png")
    bpy.ops.render.render(write_still=True)
camera.location = (6,-9,7)
aim(camera,(0,.12,.1))
bpy.ops.wm.save_as_mainfile(filepath=str(output / "apogee-craft.blend"))
