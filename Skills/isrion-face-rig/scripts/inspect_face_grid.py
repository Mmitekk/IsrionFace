import bpy, math, os, sys, json, argparse
from mathutils import Vector

def parse_args():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    p = argparse.ArgumentParser()
    p.add_argument("--fbx", required=True)
    p.add_argument("--tex", required=True)
    p.add_argument("--out", required=True)
    p.add_argument("--target-height", type=float, default=1.70, help="Target height in meters for raw static meshes (ignored if armature present or --keep-scale)")
    p.add_argument("--keep-scale", action="store_true")
    return p.parse_args(argv)

args = parse_args()
os.makedirs(args.out, exist_ok=True)

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.fbx(filepath=args.fbx)

meshes = [o for o in bpy.context.scene.objects if o.type == 'MESH' and not o.name.startswith("UCX_")]
arms   = [o for o in bpy.context.scene.objects if o.type == 'ARMATURE']
obj = max(meshes, key=lambda o: len(o.data.vertices))
arm = arms[0] if arms else None

# Detach armature/mesh from any Unreal FBX wrapper Empty (scale=0.01) BEFORE deleting helper objects
if arm is not None and arm.parent is not None:
    arm.parent = None
if obj.parent is not None and obj.parent != arm:
    obj.parent = arm

for o in list(bpy.context.scene.objects):
    if o not in (obj, arm):
        bpy.data.objects.remove(o, do_unlink=True)

source_units = "m"
if arm is not None:
    # UE SkeletalMesh FBX exports bones & mesh in centimeters (height ~170).
    # Normalize cleanly to meters (~1.70) for millimeter-calibrated face surgery;
    # build_face_rig.py converts cleanly back to Unreal centimeters (scale_length=0.01, bone scale=1.0) on export!
    h_local = max(v.co.z for v in obj.data.vertices) - min(v.co.z for v in obj.data.vertices)
    arm.scale = (1.0, 1.0, 1.0); obj.scale = (1.0, 1.0, 1.0)
    arm.location = (0.0, 0.0, 0.0); obj.location = (0.0, 0.0, 0.0)
    if h_local > 10.0:
        source_units = "cm"
        factor = 0.01
        bpy.context.view_layer.objects.active = arm
        bpy.ops.object.mode_set(mode='EDIT')
        for eb in arm.data.edit_bones:
            eb.head *= factor
            eb.tail *= factor
            eb.head_radius *= factor
            eb.tail_radius *= factor
        bpy.ops.object.mode_set(mode='OBJECT')
        if obj.data.shape_keys:
            for kb in obj.data.shape_keys.key_blocks:
                for d in kb.data:
                    d.co *= factor
        for v in obj.data.vertices:
            v.co *= factor
        obj.data.update()
elif not args.keep_scale:
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    vs = [v.co for v in obj.data.vertices]
    min_v = Vector((min(v.x for v in vs), min(v.y for v in vs), min(v.z for v in vs)))
    max_v = Vector((max(v.x for v in vs), max(v.y for v in vs), max(v.z for v in vs)))
    scale_f = args.target_height / max(1e-4, max_v.z - min_v.z)
    cx = 0.5 * (min_v.x + max_v.x); cy = 0.5 * (min_v.y + max_v.y)
    for v in obj.data.vertices:
        v.co.x = (v.co.x - cx) * scale_f
        v.co.y = (v.co.y - cy) * scale_f
        v.co.z = (v.co.z - min_v.z) * scale_f
    obj.data.update()

# Evaluate world-space bounds for head zone (top 18% of character height)
mat_w = obj.matrix_world
w_verts = [mat_w @ v.co for v in obj.data.vertices]
min_z = min(v.z for v in w_verts); max_z = max(v.z for v in w_verts)
H = max_z - min_z
head_z0 = min_z + H * 0.82
head_verts = [v for v in w_verts if v.z >= head_z0]
head_cx = 0.5 * (min(v.x for v in head_verts) + max(v.x for v in head_verts))
head_cy = 0.5 * (min(v.y for v in head_verts) + max(v.y for v in head_verts))
head_cz = min_z + H * 0.90

# Save prepared blend (always in clean meters with scale=(1,1,1))
blend_out = os.path.join(args.out, "character_prepared.blend")
bpy.ops.wm.save_as_mainfile(filepath=blend_out)

# Shadeless material for crisp landmark reading (only for render, not saved back)
mat = bpy.data.materials.new("InspectMat")
nt = mat.node_tree; nt.nodes.clear()
out_n = nt.nodes.new("ShaderNodeOutputMaterial")
em_n  = nt.nodes.new("ShaderNodeEmission")
tex_n = nt.nodes.new("ShaderNodeTexImage")
tex_n.image = bpy.data.images.load(args.tex, check_existing=True)
nt.links.new(tex_n.outputs["Color"], em_n.inputs["Color"])
nt.links.new(em_n.outputs["Emission"], out_n.inputs["Surface"])
obj.data.materials.clear(); obj.data.materials.append(mat)

scene = bpy.context.scene
scene.render.engine = 'BLENDER_EEVEE'
scene.render.resolution_x = 1024; scene.render.resolution_y = 1024
scene.view_settings.view_transform = 'Standard'
world = bpy.data.worlds.new("W"); scene.world = world
world.node_tree.nodes["Background"].inputs[0].default_value = (0.14, 0.15, 0.18, 1.0)

ortho_scale = H * 0.13  # ~0.22m for 1.70m character
cam_d = bpy.data.cameras.new("Cam"); cam_d.type = 'ORTHO'; cam_d.ortho_scale = ortho_scale
cam = bpy.data.objects.new("Cam", cam_d)
scene.collection.objects.link(cam); scene.camera = cam

# Front (-Y) & Side (+X) renders
cam.location = Vector((head_cx, head_cy - 0.65, head_cz))
cam.rotation_euler = (math.radians(90), 0, 0)
front_png = os.path.join(args.out, "face_front_raw.png")
scene.render.filepath = front_png
bpy.ops.render.render(write_still=True)

cam.location = Vector((head_cx + 0.65, head_cy - 0.04, head_cz))
cam.rotation_euler = (math.radians(90), 0, math.radians(90))
side_png = os.path.join(args.out, "face_side.png")
scene.render.filepath = side_png
bpy.ops.render.render(write_still=True)

meta = {
    "blend_prepared": blend_out,
    "has_armature": arm is not None,
    "armature_name": arm.name if arm else None,
    "mesh_name": obj.name,
    "source_units": source_units,
    "verts": len(obj.data.vertices),
    "polys": len(obj.data.polygons),
    "height_m": round(H, 4),
    "head_center": [round(head_cx, 4), round(head_cy, 4), round(head_cz, 4)],
    "ortho_scale": round(ortho_scale, 4),
    "x_range": [round(head_cx - ortho_scale * 0.5, 4), round(head_cx + ortho_scale * 0.5, 4)],
    "z_range": [round(head_cz - ortho_scale * 0.5, 4), round(head_cz + ortho_scale * 0.5, 4)],
    "front_png": front_png,
    "side_png": side_png,
}
with open(os.path.join(args.out, "inspect_meta.json"), "w") as f:
    json.dump(meta, f, indent=2)
print(json.dumps(meta, indent=2))
