"""
MythFPS creature pipeline (Blender 4.x/5.x, run with the `bpy` module or `blender -b -P`):
turns a licensed source model plus its animation clips into one game-ready FBX
  Art/Creatures/<Id>/<Id>.fbx   (one skinned mesh on an armature named "Armature",
                                 one take per clip named MYTH_<Clip>)
and a preview render Art/Creatures/<Id>/preview.png.

Recipes live in Tools/creatures/recipes.json:
  "Worker": {
    "model": "Worker/lurker.glb",            # relative to the source folder (--src)
    "clips": {                               # clip -> "<file>" or "<file>#<action name part>"
      "Idle": "Worker/lurker.glb#idle",      # an action inside the model file
      "Run":  "Worker/anims/Mutant Run.fbx"  # Mixamo "without skin" clip on the same rig
    },
    "max_tris": 60000,                       # optional decimation budget
    "yaw": 0                                 # optional extra turn so the model faces -Y (Blender front)
  }

Usage:
  python build_creature.py --src <downloads folder> --out <repo>/Art/Creatures [--only Worker] [--no-render]
"""
import argparse, json, math, os, re, sys

import bpy
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))


# --------------------------------------------------------------------------- scene helpers
def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    for action in list(bpy.data.actions):
        bpy.data.actions.remove(action)


def import_any(path):
    """Imports a model file; returns the new objects."""
    before = set(bpy.data.objects)
    ext = os.path.splitext(path)[1].lower()
    if ext == ".fbx":
        bpy.ops.import_scene.fbx(filepath=path, automatic_bone_orientation=False, ignore_leaf_bones=True)
    elif ext in (".glb", ".gltf"):
        bpy.ops.import_scene.gltf(filepath=path)
    elif ext == ".dae":
        bpy.ops.wm.collada_import(filepath=path)
    else:
        raise RuntimeError("unsupported model format: " + path)
    return [o for o in bpy.data.objects if o not in before]


def main_armature(objects):
    arms = [o for o in objects if o.type == "ARMATURE"]
    if not arms:
        raise RuntimeError("the model has no armature (rig it in Mixamo first)")
    return max(arms, key=lambda a: len(a.data.bones))


def skinned_meshes(armature):
    result = []
    for obj in bpy.data.objects:
        if obj.type != "MESH":
            continue
        uses = any(m.type == "ARMATURE" and m.object == armature for m in obj.modifiers)
        if uses or obj.parent == armature:
            result.append(obj)
    return result


def normalize_bone_name(name):
    name = name.split(":")[-1]
    name = re.sub(r"^mixamorig\d*_?", "", name, flags=re.I)
    return name.lower()


def action_fcurves(action):
    """F-curves of an action, for both legacy and layered (Blender 4.4+) actions."""
    curves = []
    layers = getattr(action, "layers", None)
    if layers:
        for layer in layers:
            for strip in layer.strips:
                for bag in getattr(strip, "channelbags", []):
                    curves.extend(bag.fcurves)
    elif hasattr(action, "fcurves"):
        curves.extend(action.fcurves)
    return curves


def remap_action(action, armature):
    """Renames bone paths of an action to the armature's bone names (namespaces may differ)."""
    by_key = {normalize_bone_name(b.name): b.name for b in armature.data.bones}
    for fcurve in action_fcurves(action):
        m = re.match(r'pose\.bones\["(.+?)"\](.*)', fcurve.data_path)
        if not m:
            continue
        bone = m.group(1)
        if bone in armature.data.bones:
            continue
        target = by_key.get(normalize_bone_name(bone))
        if target:
            fcurve.data_path = 'pose.bones["%s"]%s' % (target, m.group(2))
    return action


def find_action(part, pool):
    part_l = part.lower()
    for action in pool:
        if action.name.lower() == part_l:
            return action
    for action in pool:
        if part_l in action.name.lower():
            return action
    return None


def tri_count(obj):
    mesh = obj.data
    mesh.calc_loop_triangles()
    return len(mesh.loop_triangles)


def bake_to_world(obj):
    """Unparents an object, keeping where it is in the world."""
    world = obj.matrix_world.copy()
    obj.parent = None
    obj.matrix_world = world


def bind_rigid(obj, armature, bone_name):
    """Turns a bone-parented prop into a mesh skinned 100% to that bone."""
    world = obj.matrix_world.copy()
    obj.parent = None
    obj.matrix_world = world
    group = obj.vertex_groups.new(name=bone_name)
    group.add(list(range(len(obj.data.vertices))), 1.0, "REPLACE")
    mod = obj.modifiers.new("Armature", "ARMATURE")
    mod.object = armature


def assign_action(armature, action):
    armature.animation_data_create()
    armature.animation_data.action = action
    slots = getattr(action, "slots", None)
    if slots and getattr(armature.animation_data, "action_slot", None) is None and len(slots) > 0:
        armature.animation_data.action_slot = slots[0]


def apply_armature_transform(armature, body, actions):
    """Bakes the armature object's rotation and scale into its rest pose.

    Unreal drops the transform of the root node named "Armature", so a rig that
    imports with one (Mixamo FBX: 90 deg about X, scale 0.01) would show up
    lying down and at the wrong size. Pose rotations are relative to each
    bone's rest frame and stay valid; pose locations scale with the rig.
    """
    m = armature.matrix_world
    if all(abs(m[i][j] - (1.0 if i == j else 0.0)) < 1e-6 for i in range(4) for j in range(4)):
        return
    scale = sum(m.to_scale()) / 3.0
    bake_to_world(body)
    bpy.ops.object.select_all(action="DESELECT")
    for obj in (armature, body):
        obj.select_set(True)
    bpy.context.view_layer.objects.active = armature
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    body.parent = armature
    body.matrix_parent_inverse.identity()
    if abs(scale - 1.0) > 1e-6:
        seen = set()
        for action in actions:
            if action is None or action.name in seen:
                continue
            seen.add(action.name)
            for fcurve in action_fcurves(action):
                if fcurve.data_path.endswith(".location"):
                    for key in fcurve.keyframe_points:
                        key.co[1] *= scale
                        key.handle_left[1] *= scale
                        key.handle_right[1] *= scale
                    fcurve.update()
    print("[creature] baked armature transform (scale %.4f)" % scale)


# --------------------------------------------------------------------------- build
def build(creature_id, recipe, src, out, render):
    reset_scene()
    model_path = os.path.join(src, recipe["model"])
    objects = import_any(model_path)
    armature = main_armature(objects)
    model_actions = [a for a in bpy.data.actions]

    # Clips: actions from the model file or from Mixamo "without skin" files on the same rig.
    clips = {}
    for clip, spec in recipe["clips"].items():
        file_part, _, action_part = spec.partition("#")
        if os.path.normpath(os.path.join(src, file_part)) == os.path.normpath(model_path):
            action = find_action(action_part, model_actions) if action_part else (model_actions[0] if model_actions else None)
        else:
            before = set(bpy.data.actions)
            new_objects = import_any(os.path.join(src, file_part))
            new_actions = [a for a in bpy.data.actions if a not in before]
            action = find_action(action_part, new_actions) if action_part else (new_actions[0] if new_actions else None)
            for obj in new_objects:
                bpy.data.objects.remove(obj, do_unlink=True)
        if action is None:
            print("[creature] %s: clip %s not found in %s" % (creature_id, clip, spec))
            continue
        if action in clips.values():
            action = action.copy()
        clips[clip] = remap_action(action, armature)

    for action in list(bpy.data.actions):
        if action not in clips.values():
            bpy.data.actions.remove(action)
    for clip, action in clips.items():
        action.name = "MYTH_" + clip
        action.use_fake_user = True

    # Free the rig from helper parents (glTF roots carry the axis/scale fix) keeping its world transform.
    bake_to_world(armature)
    # Props bolted to a bone (weapons, shields, helmets) become rigid skinned parts of that bone.
    for obj in list(bpy.data.objects):
        if obj.type != "MESH" or any(m.type == "ARMATURE" for m in obj.modifiers):
            continue
        node = obj
        while node is not None and not (node.parent == armature and node.parent_type == "BONE" and node.parent_bone):
            node = node.parent
        if node is not None:
            bind_rigid(obj, armature, node.parent_bone)
    # One skinned mesh: join every part bound to the rig, drop the rest (props, helpers).
    meshes = skinned_meshes(armature)
    if not meshes:
        raise RuntimeError("no skinned mesh on the armature")
    for obj in meshes:
        if obj.parent != armature:
            bake_to_world(obj)
    for obj in list(bpy.data.objects):
        if obj is not armature and obj not in meshes:
            if obj.type in ("MESH", "EMPTY", "CAMERA", "LIGHT", "CURVE"):
                # Unparent first so removing helpers never moves the rig.
                bpy.data.objects.remove(obj, do_unlink=True)
    bpy.ops.object.select_all(action="DESELECT")
    for obj in meshes:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = meshes[0]
    if len(meshes) > 1:
        bpy.ops.object.join()
    body = bpy.context.view_layer.objects.active
    body.name = "SK_" + creature_id

    budget = recipe.get("max_tris", 60000)
    tris = tri_count(body)
    if tris > budget:
        mod = body.modifiers.new("Decimate", "DECIMATE")
        mod.ratio = budget / float(tris)
        # Decimate must run before the armature deform.
        while body.modifiers[0] != mod:
            bpy.ops.object.modifier_move_up(modifier=mod.name)
        bpy.ops.object.modifier_apply(modifier=mod.name)
        print("[creature] %s: decimated %d -> %d tris" % (creature_id, tris, tri_count(body)))

    armature.name = "Armature"  # Unreal skips a root named "Armature"
    armature.data.name = "Armature"
    if recipe.get("yaw"):
        from mathutils import Matrix
        armature.matrix_world = Matrix.Rotation(math.radians(recipe["yaw"]), 4, "Z") @ armature.matrix_world
    bpy.context.view_layer.update()
    apply_armature_transform(armature, body, list(clips.values()))
    first = clips.get("Idle") or next(iter(clips.values()), None)
    if first:
        assign_action(armature, first)

    os.makedirs(os.path.join(out, creature_id), exist_ok=True)
    fbx_path = os.path.join(out, creature_id, creature_id + ".fbx")
    bpy.ops.object.select_all(action="DESELECT")
    armature.select_set(True)
    body.select_set(True)
    bpy.ops.export_scene.fbx(
        filepath=fbx_path, use_selection=True, object_types={"ARMATURE", "MESH"},
        apply_unit_scale=True, apply_scale_options="FBX_SCALE_ALL", axis_forward="-Z", axis_up="Y",
        add_leaf_bones=False, primary_bone_axis="Y", secondary_bone_axis="X", armature_nodetype="NULL",
        mesh_smooth_type="FACE", use_tspace=True,
        bake_anim=True, bake_anim_use_all_bones=True, bake_anim_use_nla_strips=False,
        bake_anim_use_all_actions=True, bake_anim_force_startend_keying=True, bake_anim_simplify_factor=0.5,
        path_mode="COPY", embed_textures=True)
    print("[creature] %s: %s, %d tris, clips: %s" % (creature_id, fbx_path, tri_count(body), ", ".join(sorted(clips))))

    if render:
        render_preview(creature_id, armature, body, clips, os.path.join(out, creature_id, "preview.png"), recipe.get("preview_clip"))
    return sorted(clips)


def render_preview(creature_id, armature, body, clips, path, preview_clip=None):
    scene = bpy.context.scene
    pose_action = clips.get(preview_clip or "Idle") or clips.get("Idle") or next(iter(clips.values()), None)
    if pose_action:
        assign_action(armature, pose_action)
        start, end = pose_action.frame_range
        scene.frame_set(int(start + (end - start) * 0.35))
    bpy.context.view_layer.update()

    depsgraph = bpy.context.evaluated_depsgraph_get()
    evaluated = body.evaluated_get(depsgraph)
    corners = [evaluated.matrix_world @ Vector(c) for c in evaluated.bound_box]
    lo = Vector((min(c.x for c in corners), min(c.y for c in corners), min(c.z for c in corners)))
    hi = Vector((max(c.x for c in corners), max(c.y for c in corners), max(c.z for c in corners)))
    center = (lo + hi) / 2
    height = max(hi.z - lo.z, 0.1)
    width = max(hi.x - lo.x, hi.y - lo.y, 0.1)

    world = bpy.data.worlds.new("PreviewWorld")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.02, 0.022, 0.026, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.6
    scene.world = world

    def light(name, kind, energy, loc, color):
        data = bpy.data.lights.new(name, kind)
        data.energy = energy
        data.color = color
        if kind == "AREA":
            data.size = height
        obj = bpy.data.objects.new(name, data)
        obj.location = loc
        direction = center - obj.location
        obj.rotation_euler = direction.to_track_quat("-Z", "Y").to_euler()
        scene.collection.objects.link(obj)

    d = max(height, width) * 1.6
    light("Key", "AREA", 260 * height * height, center + Vector((d * 0.6, -d, height * 0.6)), (1.0, 0.85, 0.7))
    light("Rim", "AREA", 420 * height * height, center + Vector((-d * 0.7, d * 0.9, height * 0.5)), (0.35, 0.9, 0.85))
    light("Fill", "AREA", 70 * height * height, center + Vector((-d, -d * 0.6, 0)), (0.6, 0.7, 1.0))

    cam_data = bpy.data.cameras.new("Cam")
    cam_data.lens = 70
    cam = bpy.data.objects.new("Cam", cam_data)
    distance = height * 2.6 + width
    cam.location = center + Vector((distance * 0.35, -distance, height * 0.1))
    cam.rotation_euler = (center - cam.location).to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(cam)
    scene.camera = cam

    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = 48
    scene.cycles.use_denoising = True
    scene.render.resolution_x = 720
    scene.render.resolution_y = 960
    scene.render.film_transparent = False
    scene.view_settings.view_transform = "AgX" if "AgX" in [v.identifier for v in scene.view_settings.bl_rna.properties["view_transform"].enum_items] else "Filmic"
    scene.render.filepath = path
    bpy.ops.render.render(write_still=True)
    print("[creature] %s: preview %s" % (creature_id, path))


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    parser = argparse.ArgumentParser()
    parser.add_argument("--src", required=True)
    parser.add_argument("--out", required=True)
    parser.add_argument("--recipes", default=os.path.join(HERE, "recipes.json"))
    parser.add_argument("--only", action="append")
    parser.add_argument("--no-render", action="store_true")
    args = parser.parse_args(argv)
    with open(args.recipes, encoding="utf-8") as f:
        recipes = json.load(f)
    failed = []
    for creature_id, recipe in recipes.items():
        if creature_id.startswith("_") or (args.only and creature_id not in args.only):
            continue
        try:
            build(creature_id, recipe, args.src, args.out, not args.no_render)
        except Exception as exc:
            failed.append(creature_id)
            print("[creature] %s FAILED: %s" % (creature_id, exc))
    if failed:
        print("[creature] failed: " + ", ".join(failed))
        sys.exit(1)


if __name__ == "__main__":
    main()
