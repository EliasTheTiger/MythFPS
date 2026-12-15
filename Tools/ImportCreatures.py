"""
MythFPS: imports the rigged, animated creature models from Art/Creatures/<Id>/<Id>.fbx
into /Game/Myth/Creatures/<Id> with the names the game looks for (AI/MythCreatureProfiles.h):
  SK_<Id>          skeletal mesh (its own skeleton SKEL_<Id>, physics asset PHYS_<Id>)
  A_<Id>_<Clip>    one animation sequence per take named "MYTH_<Clip>" in the FBX
Each FBX is produced by Tools/creatures/build_creature.py (Blender) from a licensed source
model (see Art/Creatures/CREDITS.md). Run after SetupAssets.py / SetupArt.py:
  UnrealEditor-Cmd.exe MythFPS.uproject -run=pythonscript -script="<abs>/Tools/ImportCreatures.py" -unattended -nop4 -nosplash -AllowCommandletRendering
Re-running replaces every creature that has an FBX. Creatures without an FBX keep the
game's fallback look.
"""
import os, re, glob
import unreal

PROJECT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SOURCE = os.path.join(PROJECT, "Art", "Creatures")
ROOT = "/Game/Myth/Creatures"
EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
REGISTRY = unreal.AssetRegistryHelpers.get_asset_registry()
CLIP_RE = re.compile(r"MYTH_([A-Za-z]+[0-9]?)")


def log(msg):
    unreal.log("[MythCreatures] " + msg)


def warn(msg):
    unreal.log_warning("[MythCreatures] " + msg)


def class_name(asset_data):
    try:
        return str(asset_data.asset_class_path.asset_name)
    except Exception:
        return str(asset_data.asset_class)


def legacy_fbx_options():
    """Options for the classic FBX importer (used only if the Interchange import gives no mesh)."""
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", True)
    ui.set_editor_property("import_as_skeletal", True)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_SKELETAL_MESH)
    ui.set_editor_property("import_animations", True)
    ui.set_editor_property("import_materials", True)
    ui.set_editor_property("import_textures", True)
    ui.set_editor_property("create_physics_asset", True)
    ui.skeletal_mesh_import_data.set_editor_property("import_morph_targets", True)
    ui.anim_sequence_import_data.set_editor_property("animation_length", unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
    return ui


def interchange_options():
    """Default Interchange pipeline with clips snapped to whole frames.

    Without it, a take whose length is not a whole number of frames at the import rate
    (Mixamo / Blender exports at 30 fps imported at 24: 4.8 s, 1.933 s...) fails with
    "animation length ... must be snapped to the closest frame boundary" and the clip is
    dropped (Chthonian lost all 13, Ushumgal and Worker most of theirs)."""
    try:
        pipeline = unreal.InterchangeGenericAssetsPipeline()
        anim = pipeline.get_editor_property("animation_pipeline")
        anim.set_editor_property("frame_alignment", unreal.InterchangeFrameAlignment.SNAP_TO_CLOSEST)
        override = unreal.InterchangePipelineStackOverride()
        override.add_pipeline(pipeline)
        return override
    except Exception as exc:
        warn("Interchange options unavailable (%s): importing with the project defaults" % exc)
        return None


def run_import(fbx, dest, options=None):
    task = unreal.AssetImportTask()
    task.filename = fbx
    task.destination_path = dest
    task.automated = True
    task.replace_existing = True
    task.save = True
    if options is not None:
        task.options = options
    TOOLS.import_asset_tasks([task])


def assets_in(folder):
    REGISTRY.scan_paths_synchronous([folder], True)
    return REGISTRY.get_assets_by_path(folder, recursive=True)


def rename(asset_data, new_path):
    old_path = str(asset_data.package_name) + "." + str(asset_data.asset_name)
    new_object_path = new_path + "." + new_path.rsplit("/", 1)[1]
    if old_path == new_object_path:
        return True
    if EAL.does_asset_exist(new_path):
        EAL.delete_asset(new_path)
    if not EAL.rename_asset(old_path, new_path):
        warn("could not rename %s -> %s" % (old_path, new_path))
        return False
    return True


def fix_redirectors(folder):
    redirectors = []
    for data in assets_in(folder):
        if class_name(data) == "ObjectRedirector":
            obj = EAL.load_asset(str(data.package_name))
            if obj:
                redirectors.append(obj)
    if redirectors:
        try:
            TOOLS.fixup_referencers(redirectors)
        except Exception as exc:
            warn("redirector fixup failed: %s" % exc)


def import_creature(creature_id, fbx):
    dest = ROOT + "/" + creature_id
    if EAL.does_directory_exist(dest):
        EAL.delete_directory(dest)
    EAL.make_directory(dest)

    run_import(fbx, dest, interchange_options())
    found = assets_in(dest)
    if not any(class_name(d) == "SkeletalMesh" for d in found):
        warn("%s: default import produced no skeletal mesh, retrying with the classic FBX importer" % creature_id)
        run_import(fbx, dest, legacy_fbx_options())
        found = assets_in(dest)

    meshes = [d for d in found if class_name(d) == "SkeletalMesh"]
    if not meshes:
        warn("%s: no skeletal mesh in %s" % (creature_id, fbx))
        return False
    rename(meshes[0], dest + "/SK_" + creature_id)
    for extra in meshes[1:]:
        warn("%s: extra skeletal mesh %s ignored (join meshes in Blender)" % (creature_id, extra.asset_name))

    for data in found:
        kind = class_name(data)
        if kind == "Skeleton":
            rename(data, dest + "/SKEL_" + creature_id)
        elif kind == "PhysicsAsset":
            rename(data, dest + "/PHYS_" + creature_id)

    clips = []
    for data in found:
        if class_name(data) != "AnimSequence":
            continue
        match = CLIP_RE.search(str(data.asset_name))
        if not match:
            warn("%s: animation %s has no MYTH_<Clip> take name, left as is" % (creature_id, data.asset_name))
            continue
        clip = match.group(1)
        if rename(data, "%s/A_%s_%s" % (dest, creature_id, clip)):
            clips.append(clip)
            seq = EAL.load_asset("%s/A_%s_%s" % (dest, creature_id, clip))
            if seq:
                # The game removes horizontal root motion itself; keep the clips as authored.
                try:
                    seq.set_editor_property("enable_root_motion", False)
                    seq.set_editor_property("force_root_lock", False)
                except Exception:
                    pass
                EAL.save_loaded_asset(seq)

    fix_redirectors(dest)
    EAL.save_directory(dest, only_if_is_dirty=False, recursive=True)
    log("%s: mesh + %d clips (%s)" % (creature_id, len(clips), ", ".join(sorted(clips))))
    return True


def main():
    if not os.path.isdir(SOURCE):
        warn("no Art/Creatures folder: nothing to import")
        return
    if not EAL.does_directory_exist(ROOT):
        EAL.make_directory(ROOT)
    done = 0
    for folder in sorted(glob.glob(os.path.join(SOURCE, "*"))):
        creature_id = os.path.basename(folder)
        fbx = os.path.join(folder, creature_id + ".fbx")
        if os.path.isdir(folder) and os.path.isfile(fbx):
            if import_creature(creature_id, fbx):
                done += 1
    log("imported %d creatures" % done)


main()
