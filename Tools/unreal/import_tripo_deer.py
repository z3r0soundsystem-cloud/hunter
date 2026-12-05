"""
Unreal Editor Python: import the re-rigged Tripo red deer (from Tools/blender/rerig_tripo_deer.py).

  UnrealEditor-Cmd ForestHunt.uproject -ExecutePythonScript=<abs path>/Tools/unreal/import_tripo_deer.py

Creates in /Game/ForestHunt/Models/Deer:
  SK_RedDeer (+ _Skeleton, _PhysicsAsset), T_RedDeer_D, M_RedDeer,
  A_RedDeer_Idle / Graze / Walk / Run / Death
"""
import glob
import os

import unreal

PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = os.path.join(PROJ, "Downloads", "tripo_deer", "out")
DEST = "/Game/ForestHunt/Models/Deer"
CLIPS = ["Idle", "Graze", "Walk", "Run", "Death"]
eal = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()


def log(msg):
    unreal.log("DEERIMP: " + msg)


def task(filename, dest_name, options):
    t = unreal.AssetImportTask()
    t.filename = filename
    t.destination_path = DEST
    t.destination_name = dest_name
    t.automated = True
    t.replace_existing = True
    t.save = True
    t.options = options
    return t


def find(cls, name_part):
    for p in eal.list_assets(DEST, recursive=False):
        a = eal.load_asset(p)
        if isinstance(a, cls) and name_part in a.get_name():
            return a
    return None


# --- mesh + skeleton ---
ui = unreal.FbxImportUI()
ui.import_mesh = True
ui.import_as_skeletal = True
ui.import_animations = False
ui.import_materials = False
ui.import_textures = False
ui.create_physics_asset = True
ui.mesh_type_to_import = unreal.FBXImportType.FBXIT_SKELETAL_MESH
ui.skeletal_mesh_import_data.set_editor_property("import_morph_targets", False)
ui.skeletal_mesh_import_data.set_editor_property("convert_scene", True)
tools.import_asset_tasks([task(os.path.join(SRC, "SK_RedDeer.fbx"), "SK_RedDeer", ui)])
mesh = find(unreal.SkeletalMesh, "SK_RedDeer")
if mesh is None:
    raise RuntimeError("SK_RedDeer did not import")
skel = mesh.get_editor_property("skeleton")
log(f"mesh {mesh.get_path_name()} skeleton {skel.get_path_name()} bounds origin {mesh.get_bounds().origin} extent {mesh.get_bounds().box_extent}")

# --- texture + material ---
tex_src = glob.glob(os.path.join(PROJ, "Downloads", "tripo_deer", "*.fbm", "*.png"))[0]
tt = unreal.AssetImportTask()
tt.filename, tt.destination_path, tt.destination_name = tex_src, DEST, "T_RedDeer_D"
tt.automated = tt.replace_existing = tt.save = True
tools.import_asset_tasks([tt])
tex = eal.load_asset(f"{DEST}/T_RedDeer_D")
tex.set_editor_property("max_texture_size", 2048)
tex.set_editor_property("srgb", True)
eal.save_loaded_asset(tex)

mat_path = f"{DEST}/M_RedDeer"
if eal.does_asset_exist(mat_path):
    eal.delete_asset(mat_path)
mat = tools.create_asset("M_RedDeer", DEST, unreal.Material, unreal.MaterialFactoryNew())
mel = unreal.MaterialEditingLibrary
ts = mel.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -400, 0)
ts.texture = tex
mel.connect_material_property(ts, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
rough = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 250)
rough.r = 0.8
mel.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
spec = mel.create_material_expression(mat, unreal.MaterialExpressionConstant, -400, 350)
spec.r = 0.25
mel.connect_material_property(spec, "", unreal.MaterialProperty.MP_SPECULAR)
mat.set_editor_property("used_with_skeletal_mesh", True)
mel.recompile_material(mat)
eal.save_loaded_asset(mat)

mats = mesh.get_editor_property("materials")
for m in mats:
    m.set_editor_property("material_interface", mat)
mesh.set_editor_property("materials", mats)
eal.save_loaded_asset(mesh)

# --- animations ---
for clip in CLIPS:
    a = unreal.FbxImportUI()
    a.import_mesh = False
    a.import_as_skeletal = True
    a.import_animations = True
    a.import_materials = False
    a.import_textures = False
    a.skeleton = skel
    a.mesh_type_to_import = unreal.FBXImportType.FBXIT_ANIMATION
    a.anim_sequence_import_data.set_editor_property("convert_scene", True)
    a.anim_sequence_import_data.set_editor_property("import_bone_tracks", True)
    a.anim_sequence_import_data.set_editor_property("animation_length", unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME)
    tools.import_asset_tasks([task(os.path.join(SRC, f"A_RedDeer_{clip}.fbx"), f"A_RedDeer_{clip}", a)])

for p in eal.list_assets(DEST, recursive=False):
    a = eal.load_asset(p)
    extra = ""
    if isinstance(a, unreal.AnimSequence):
        extra = f" length {a.get_play_length():.2f}s skeleton {a.get_editor_property('skeleton').get_name()}"
        a.set_editor_property("enable_root_motion", False)
        eal.save_loaded_asset(a)
    log(f"asset {a.get_class().get_name()} {p}{extra}")

log("done")
