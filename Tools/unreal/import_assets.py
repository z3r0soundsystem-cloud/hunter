"""
Unreal Editor Python: import the downloaded Poly Haven assets. Safe to re-run.

Reads Tools/assets/polyhaven_assets.json and Downloads/polyhaven/ (from
Tools/assets/download_polyhaven.py) and imports:

  models    glTF -> /Game/Forest/<Trees|Plants|Rocks>/<id>/  (meshes, materials, textures)
            Nanite on for every mesh; trees use Nanite voxel foliage (ShapePreservation
            Voxelize), small plants use Preserve Area so they don't thin out in the distance.
  textures  -> /Game/Forest/Textures/<id>/T_<id>_{BaseColor,Normal,Roughness}

Already-imported assets are skipped unless REIMPORT is set.
"""
import json
import os

import unreal

REIMPORT = False
AMBIENTCG_TEXTURES = ["Grass004"]  # see Tools/assets/download_ambientcg.py
PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SRC = os.path.join(PROJ, "Downloads", "polyhaven")
CFG = json.load(open(os.path.join(PROJ, "Tools", "assets", "polyhaven_assets.json")))

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
registry = unreal.AssetRegistryHelpers.get_asset_registry()
EAL = unreal.EditorAssetLibrary


def log(msg):
    unreal.log("FH: " + msg)


def task(filename, dest, name=None):
    t = unreal.AssetImportTask()
    t.filename = filename
    t.destination_path = dest
    if name:
        t.destination_name = name
    t.replace_existing = True
    t.automated = True
    t.save = True
    return t


def assets_in(path, cls_name):
    return [a for a in registry.get_assets_by_path(path, recursive=True) if str(a.asset_class_path.asset_name) == cls_name]


def import_model(folder, asset_id):
    dest = f"/Game/Forest/{folder}/{asset_id}"
    if assets_in(dest, "StaticMesh") and not REIMPORT:
        return "skipped, " + set_nanite(folder, asset_id)
    src_dir = os.path.join(SRC, folder, asset_id)
    gltf = [f for f in os.listdir(src_dir) if f.endswith(".gltf")] if os.path.isdir(src_dir) else []
    if not gltf:
        unreal.log_warning(f"FH: {asset_id}: not downloaded")
        return "missing"
    asset_tools.import_asset_tasks([task(os.path.join(src_dir, gltf[0]), dest)])
    return "imported, " + set_nanite(folder, asset_id)


def set_nanite(folder, asset_id):
    """Nanite on. Leafy meshes use Preserve Area (keeps thin leaf cards from thinning out at
    distance). 5.8's Voxelize mode was tried for trees: it needs r.Nanite.Foliage and still drew
    the masked leaf cards as solid triangles, so it isn't used. Rocks and dead wood: default."""
    preservation = {
        "Trees": unreal.NaniteShapePreservation.PRESERVE_AREA,
        "Plants": unreal.NaniteShapePreservation.PRESERVE_AREA,
        "Rocks": unreal.NaniteShapePreservation.NONE,
    }[folder]
    if asset_id.startswith(("dead_tree", "tree_stump")):
        preservation = unreal.NaniteShapePreservation.NONE
    meshes = assets_in(f"/Game/Forest/{folder}/{asset_id}", "StaticMesh")
    changed = 0
    for a in meshes:
        mesh = a.get_asset()
        ns = mesh.get_editor_property("nanite_settings")
        if ns.get_editor_property("enabled") and ns.get_editor_property("shape_preservation") == preservation:
            continue
        ns.set_editor_property("enabled", True)
        ns.set_editor_property("shape_preservation", preservation)
        mesh.set_editor_property("nanite_settings", ns)
        EAL.save_loaded_asset(mesh)
        changed += 1
    return f"{len(meshes)} mesh(es), {changed} Nanite setting(s) changed"


def import_texture_set(asset_id):
    dest = f"/Game/Forest/Textures/{asset_id}"
    if EAL.does_asset_exist(f"{dest}/T_{asset_id}_BaseColor") and not REIMPORT:
        return "skipped"
    src_dir = os.path.join(SRC, "Textures", asset_id)
    if not os.path.isdir(src_dir):  # ambientCG sets (Tools/assets/download_ambientcg.py) use the same layout
        src_dir = os.path.join(PROJ, "Downloads", "ambientcg", "Textures", asset_id)
    if not os.path.isdir(src_dir):
        unreal.log_warning(f"FH: {asset_id}: not downloaded")
        return "missing"
    tasks, kinds = [], []
    for f in sorted(os.listdir(src_dir)):
        stem, _ = os.path.splitext(f)
        kind = stem.rsplit("_", 1)[-1]
        if kind in ("BaseColor", "Normal", "Roughness"):
            tasks.append(task(os.path.join(src_dir, f), dest, f"T_{asset_id}_{kind}"))
            kinds.append(kind)
    asset_tools.import_asset_tasks(tasks)
    for kind in kinds:
        tex = EAL.load_asset(f"{dest}/T_{asset_id}_{kind}")
        if kind == "Normal":
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            tex.set_editor_property("srgb", False)
        elif kind == "Roughness":
            tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
            tex.set_editor_property("srgb", False)
        EAL.save_loaded_asset(tex)
    return ", ".join(kinds)


def masked_parent(parent):
    """The glTF importer's alpha-mask parent matching an opaque/blend parent (keeps _DS)."""
    name = parent.get_name().replace("_Blend", "_Mask").replace("_Opaque", "_Mask")
    return EAL.load_asset(parent.get_path_name().rsplit("/", 1)[0] + "/" + name)


def fix_foliage_alpha(folder, asset_id):
    """Make leaf / twig cards cut out properly.

    Poly Haven's glTF files point at JPG diffuse maps (no alpha) and mark leaves as alpha
    *blend* (translucent), which Nanite can't draw, so the trees render bare. For every
    <part>_diffalpha PNG made by Tools/assets/fetch_alpha_maps.py, import it, and switch
    the matching material instance to the alpha *mask* parent using that texture. Any
    other translucent material is switched to masked as well."""
    dest = f"/Game/Forest/{folder}/{asset_id}"
    mis = {str(a.asset_name): a.get_asset() for a in assets_in(dest, "MaterialInstanceConstant")}
    tex_dir = os.path.join(SRC, folder, asset_id, "textures")
    fixed = []
    packed = [f for f in os.listdir(tex_dir) if "_diffalpha_" in f] if os.path.isdir(tex_dir) else []
    for f in packed:
        part = f[len(asset_id) + 1:].split("diffalpha_")[0].rstrip("_")  # "leaves", "twig", ""
        mi = mis.get(f"{asset_id}_{part}" if part else asset_id)
        if not mi:
            unreal.log_warning(f"FH: {asset_id}: no material instance for {f}")
            continue
        tex_name = f"T_{asset_id}_{part or 'main'}_DiffAlpha"
        tex_path = f"{dest}/Textures/{tex_name}"
        if not EAL.does_asset_exist(tex_path) or REIMPORT:
            asset_tools.import_asset_tasks([task(os.path.join(tex_dir, f), f"{dest}/Textures", tex_name)])
        tex = EAL.load_asset(tex_path)
        parent = masked_parent(mi.get_editor_property("parent"))
        if parent:
            unreal.MaterialEditingLibrary.set_material_instance_parent(mi, parent)
        unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(mi, "BaseColorTexture", tex)
        unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi, "AlphaCutoff", 0.5)
        unreal.MaterialEditingLibrary.update_material_instance(mi)
        EAL.save_loaded_asset(mi)
        fixed.append(str(mi.get_name()))
    for name, mi in mis.items():
        parent = mi.get_editor_property("parent")
        if str(mi.get_name()) in fixed or not parent or "_Blend" not in parent.get_name():
            continue
        unreal.MaterialEditingLibrary.set_material_instance_parent(mi, masked_parent(parent))
        unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi, "AlphaCutoff", 0.5)
        unreal.MaterialEditingLibrary.update_material_instance(mi)
        EAL.save_loaded_asset(mi)
        fixed.append(str(mi.get_name()))
    return fixed


def main():
    for folder, ids in CFG["models"].items():
        for asset_id in ids:
            log(f"{folder}/{asset_id}: {import_model(folder, asset_id)}")
            fixed = fix_foliage_alpha(folder, asset_id)
            if fixed:
                log(f"{folder}/{asset_id}: masked foliage material(s) {', '.join(fixed)}")
    for asset_id in CFG["textures"] + AMBIENTCG_TEXTURES:
        log(f"Textures/{asset_id}: {import_texture_set(asset_id)}")


main()
