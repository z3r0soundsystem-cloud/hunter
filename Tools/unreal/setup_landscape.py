"""
Unreal Editor Python: paint layers and material for the forest landscape. Safe to re-run.

  1. Imports Terrain/Layer_*.png (from Tools/terrain/make_weightmaps.py) as the
     landscape's ForestFloor, Grass, Dirt, Rock and Mud paint layers.
  2. Builds /Game/Forest/Materials/M_ForestLandscape from the ground textures in
     /Game/Forest/Textures (see import_assets.py) and assigns it to the landscape.
     Skipped when the textures aren't imported yet.

Run with /Game/Maps/L_Forest open:  Tools > Execute Python Script > Tools/unreal/setup_landscape.py
Needs the ForestHuntEditor module (C++) for the weightmap import.
"""
import os

import unreal

PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
TERRAIN = os.path.join(PROJ, "Terrain")
LAYERS = ["ForestFloor", "Grass", "Dirt", "Rock", "Mud"]
MATERIAL_PATH = "/Game/Forest/Materials/M_ForestLandscape"
TEX_DIR = "/Game/Forest/Textures"

# Per layer: texture set name in TEX_DIR, near tile size and far tile size (metres), and a colour
# tint (multiplied in) to pull the look toward a green, temperate forest.
LAYER_TEXTURES = {
    "ForestFloor": ("forrest_ground_01", 2.5, 12.0, (0.8, 1.0, 0.75)),   # grassy, mossy ground
    "Grass": ("Grass004", 3.0, 14.0, (0.95, 1.0, 0.9)),                  # ambientCG meadow grass
    "Dirt": ("forest_leaves_02", 3.0, 14.0, (0.85, 1.0, 0.8)),           # leaf litter with moss
    "Rock": ("mossy_rock", 4.0, 20.0, (1.0, 1.0, 1.0)),
    "Mud": ("mud_forest", 2.5, 12.0, (1.0, 1.0, 1.0)),
}
# Distance (cm) over which the near tiling fades into the far tiling.
BLEND_START, BLEND_END = 1500.0, 6000.0

MEL = unreal.MaterialEditingLibrary
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def log(msg):
    unreal.log("FH: " + msg)


def get_landscape():
    for a in eas.get_all_level_actors():
        if isinstance(a, unreal.Landscape):
            return a
    raise RuntimeError("No landscape in the open level")


def import_layers(landscape):
    pngs = [os.path.join(TERRAIN, f"Layer_{n}.png") for n in LAYERS]
    missing = [p for p in pngs if not os.path.exists(p)]
    if missing:
        raise RuntimeError(f"Run Tools/terrain/make_weightmaps.py first, missing {missing}")
    n = unreal.ForestLandscapeLibrary.import_landscape_weightmaps(landscape, LAYERS, pngs)
    log(f"imported {n} weightmaps")


def tex(name, suffix):
    path = f"{TEX_DIR}/{name}/T_{name}_{suffix}"
    return unreal.EditorAssetLibrary.load_asset(path)


def expr(mat, cls, x, y):
    return MEL.create_material_expression(mat, cls, x, y)


def sample(mat, texture, uv, x, y, sampler_type):
    s = expr(mat, unreal.MaterialExpressionTextureSample, x, y)
    s.set_editor_property("texture", texture)
    s.set_editor_property("sampler_type", sampler_type)
    # Shared wrap sampler so 20+ samples don't hit the 16-sampler limit.
    s.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
    MEL.connect_material_expressions(uv, "", s, "UVs")
    return s


def build_material():
    for name, _, _, _ in LAYER_TEXTURES.values():
        if not tex(name, "BaseColor"):
            log(f"textures for {name} not imported yet, skipping material")
            return None

    if unreal.EditorAssetLibrary.does_asset_exist(MATERIAL_PATH):
        unreal.EditorAssetLibrary.delete_asset(MATERIAL_PATH)
    folder, asset = MATERIAL_PATH.rsplit("/", 1)
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(asset, folder, unreal.Material, unreal.MaterialFactoryNew())

    # Distance fade: 0 near, 1 far
    depth = expr(mat, unreal.MaterialExpressionPixelDepth, -2200, -400)
    sub = expr(mat, unreal.MaterialExpressionSubtract, -2050, -400)
    sub.set_editor_property("const_b", BLEND_START)
    MEL.connect_material_expressions(depth, "", sub, "A")
    div = expr(mat, unreal.MaterialExpressionDivide, -1900, -400)
    div.set_editor_property("const_b", BLEND_END - BLEND_START)
    MEL.connect_material_expressions(sub, "", div, "A")
    fade = expr(mat, unreal.MaterialExpressionSaturate, -1750, -400)
    MEL.connect_material_expressions(div, "", fade, "")

    blends = {}
    for i, (out, y) in enumerate((("BaseColor", 0), ("Normal", 600), ("Roughness", 1200))):
        b = expr(mat, unreal.MaterialExpressionLandscapeLayerBlend, -300, y)
        layers = []
        for n in LAYERS:
            li = unreal.LayerBlendInput()
            li.set_editor_property("layer_name", n)
            li.set_editor_property("blend_type", unreal.LandscapeLayerBlendType.LB_WEIGHT_BLEND)
            layers.append(li)
        b.set_editor_property("layers", layers)
        blends[out] = b

    flat = expr(mat, unreal.MaterialExpressionConstant3Vector, -1000, 2000)
    flat.set_editor_property("constant", unreal.LinearColor(0, 0, 1, 0))

    for li, n in enumerate(LAYERS):
        name, near_m, far_m, tint = LAYER_TEXTURES[n]
        y = li * 420 - 600
        # Landscape quads are 1 m here, so MappingScale is the tile size in metres.
        uv_near = expr(mat, unreal.MaterialExpressionLandscapeLayerCoords, -1900, y)
        uv_near.set_editor_property("mapping_scale", near_m)
        uv_far = expr(mat, unreal.MaterialExpressionLandscapeLayerCoords, -1900, y + 120)
        uv_far.set_editor_property("mapping_scale", far_m)

        bc_near = sample(mat, tex(name, "BaseColor"), uv_near, -1600, y, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
        bc_far = sample(mat, tex(name, "BaseColor"), uv_far, -1600, y + 140, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
        bc = expr(mat, unreal.MaterialExpressionLinearInterpolate, -1300, y)
        MEL.connect_material_expressions(bc_near, "RGB", bc, "A")
        MEL.connect_material_expressions(bc_far, "RGB", bc, "B")
        MEL.connect_material_expressions(fade, "", bc, "Alpha")
        tint_c = expr(mat, unreal.MaterialExpressionConstant3Vector, -1300, y - 80)
        tint_c.set_editor_property("constant", unreal.LinearColor(tint[0], tint[1], tint[2], 1.0))
        tinted = expr(mat, unreal.MaterialExpressionMultiply, -1150, y)
        MEL.connect_material_expressions(bc, "", tinted, "A")
        MEL.connect_material_expressions(tint_c, "", tinted, "B")
        MEL.connect_material_expressions(tinted, "", blends["BaseColor"], f"Layer {n}")

        # Normal and roughness from the near tiling; normal flattens with distance to hide tiling.
        nrm = sample(mat, tex(name, "Normal"), uv_near, -1600, y + 280, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        nl = expr(mat, unreal.MaterialExpressionLinearInterpolate, -1300, y + 280)
        MEL.connect_material_expressions(nrm, "RGB", nl, "A")
        MEL.connect_material_expressions(flat, "", nl, "B")
        MEL.connect_material_expressions(fade, "", nl, "Alpha")
        MEL.connect_material_expressions(nl, "", blends["Normal"], f"Layer {n}")

        rough = tex(name, "Roughness")
        if rough:
            # Roughness textures are imported as TC_MASKS, so the sampler type must be Masks
            # (a mismatch fails the compile and the landscape falls back to the grid material).
            r = sample(mat, rough, uv_near, -1000, y + 280, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
            MEL.connect_material_expressions(r, "R", blends["Roughness"], f"Layer {n}")
        else:
            c = expr(mat, unreal.MaterialExpressionConstant, -1000, y + 280)
            c.set_editor_property("r", 0.9)
            MEL.connect_material_expressions(c, "", blends["Roughness"], f"Layer {n}")

    MEL.connect_material_property(blends["BaseColor"], "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(blends["Normal"], "", unreal.MaterialProperty.MP_NORMAL)
    MEL.connect_material_property(blends["Roughness"], "", unreal.MaterialProperty.MP_ROUGHNESS)
    MEL.recompile_material(mat)
    unreal.EditorAssetLibrary.save_loaded_asset(mat)
    log(f"built {MATERIAL_PATH}")
    return mat


def main():
    landscape = get_landscape()
    import_layers(landscape)
    mat = build_material()
    if mat:
        landscape.set_editor_property("landscape_material", mat)
        log("material assigned to landscape")


main()
