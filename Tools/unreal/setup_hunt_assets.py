"""
Unreal Editor Python: the few assets the step 3 C++ needs, plus thin Blueprint wrappers.

Run after Tools/assets/copy_template_content.py and the C++ build:

  UnrealEditor-Cmd ForestHunt.uproject /Game/Maps/L_Forest -ExecutePythonScript=Tools/unreal/setup_hunt_assets.py

Creates under /Game/ForestHunt:
  Materials/M_Decal_BulletHole   deferred decal: dark hole with a soft scorched rim
  Materials/M_Decal_Blood        deferred decal: dark red splat
  Materials/M_ImpactDust         translucent puff (Color, Opacity parameters) for AHuntImpactPuff
  Blueprints/BP_HuntCharacter, BP_HuntDeer, BP_ForestHuntGameMode   (no logic: C++ does the work;
      designers can swap meshes and tune numbers here)
and sets L_Forest's game mode override to BP_ForestHuntGameMode.
"""
import unreal

MAT = "/Game/ForestHunt/Materials"
BP = "/Game/ForestHunt/Blueprints"
mel = unreal.MaterialEditingLibrary
at = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary


def log(msg):
    unreal.log("FH: " + msg)


def new_material(name):
    path = f"{MAT}/{name}"
    if eal.does_asset_exist(path):
        eal.delete_asset(path)
    return at.create_asset(name, MAT, unreal.Material, unreal.MaterialFactoryNew())


def radial_mask(m, x, y, hardness):
    """1 at the centre of the UV square, 0 at the edge: 1 - saturate(length(uv - 0.5) * 2) ^ hardness."""
    uv = mel.create_material_expression(m, unreal.MaterialExpressionTextureCoordinate, x - 900, y)
    half = mel.create_material_expression(m, unreal.MaterialExpressionConstant2Vector, x - 900, y + 120)
    half.set_editor_property("r", 0.5)
    half.set_editor_property("g", 0.5)
    sub = mel.create_material_expression(m, unreal.MaterialExpressionSubtract, x - 700, y)
    mel.connect_material_expressions(uv, "", sub, "A")
    mel.connect_material_expressions(half, "", sub, "B")
    length = mel.create_material_expression(m, unreal.MaterialExpressionLength, x - 550, y)
    mel.connect_material_expressions(sub, "", length, "")
    two = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, x - 420, y)
    two.set_editor_property("const_b", 2.0)
    mel.connect_material_expressions(length, "", two, "A")
    sat = mel.create_material_expression(m, unreal.MaterialExpressionSaturate, x - 300, y)
    mel.connect_material_expressions(two, "", sat, "")
    inv = mel.create_material_expression(m, unreal.MaterialExpressionOneMinus, x - 200, y)
    mel.connect_material_expressions(sat, "", inv, "")
    pw = mel.create_material_expression(m, unreal.MaterialExpressionPower, x - 100, y)
    pw.set_editor_property("const_exponent", hardness)
    mel.connect_material_expressions(inv, "", pw, "Base")
    return pw


def decal(name, color, roughness, hardness):
    m = new_material(name)
    m.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    c = mel.create_material_expression(m, unreal.MaterialExpressionConstant3Vector, -400, -200)
    c.set_editor_property("constant", unreal.LinearColor(*color, 1))
    mel.connect_material_property(c, "", unreal.MaterialProperty.MP_BASE_COLOR)
    r = mel.create_material_expression(m, unreal.MaterialExpressionConstant, -400, -50)
    r.set_editor_property("r", roughness)
    mel.connect_material_property(r, "", unreal.MaterialProperty.MP_ROUGHNESS)
    mask = radial_mask(m, 0, 200, hardness)
    mel.connect_material_property(mask, "", unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    log(f"{name}: decal material")


def dust():
    m = new_material("M_ImpactDust")
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    col = mel.create_material_expression(m, unreal.MaterialExpressionVectorParameter, -500, -200)
    col.set_editor_property("parameter_name", "Color")
    col.set_editor_property("default_value", unreal.LinearColor(0.35, 0.3, 0.22, 1))
    mel.connect_material_property(col, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    op = mel.create_material_expression(m, unreal.MaterialExpressionScalarParameter, -500, 0)
    op.set_editor_property("parameter_name", "Opacity")
    op.set_editor_property("default_value", 0.6)
    # Soft edge: fade where the sphere surface turns away from the camera (Fresnel).
    fr = mel.create_material_expression(m, unreal.MaterialExpressionFresnel, -500, 150)
    inv = mel.create_material_expression(m, unreal.MaterialExpressionOneMinus, -350, 150)
    mel.connect_material_expressions(fr, "", inv, "")
    mul = mel.create_material_expression(m, unreal.MaterialExpressionMultiply, -200, 50)
    mel.connect_material_expressions(op, "", mul, "A")
    mel.connect_material_expressions(inv, "", mul, "B")
    mel.connect_material_property(mul, "", unreal.MaterialProperty.MP_OPACITY)
    mel.recompile_material(m)
    eal.save_loaded_asset(m)
    log("M_ImpactDust: translucent puff material")


def blueprint(name, parent):
    path = f"{BP}/{name}"
    if eal.does_asset_exist(path):
        return eal.load_asset(path)
    f = unreal.BlueprintFactory()
    f.set_editor_property("parent_class", parent)
    bp = at.create_asset(name, BP, unreal.Blueprint, f)
    eal.save_loaded_asset(bp)
    log(f"{name}: Blueprint child of {parent.static_class().get_name()}")
    return bp


def main():
    decal("M_Decal_BulletHole", (0.02, 0.018, 0.015), 0.9, 1.6)
    decal("M_Decal_Blood", (0.12, 0.004, 0.004), 0.25, 0.8)
    dust()

    blueprint("BP_HuntCharacter", unreal.HuntCharacter)
    blueprint("BP_HuntDeer", unreal.HuntDeer)
    gm = blueprint("BP_ForestHuntGameMode", unreal.ForestHuntGameMode)
    # Point the game mode's pawn at the Blueprint wrapper so tweaks there show up in game.
    cdo = unreal.get_default_object(gm.generated_class())
    cdo.set_editor_property("default_pawn_class", eal.load_blueprint_class(f"{BP}/BP_HuntCharacter"))
    eal.save_loaded_asset(gm)

    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if world and world.get_name() == "L_Forest":
        ws = world.get_world_settings()
        ws.set_editor_property("default_game_mode", gm.generated_class())
        # Start on the edge of the big north-east meadow (ground ~8286 cm there) instead of the map centre.
        eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
        starts = [a for a in eas.get_all_level_actors() if isinstance(a, unreal.PlayerStart)]
        for s in starts:
            s.set_actor_location_and_rotation(unreal.Vector(129500, 135500, 8400), unreal.Rotator(0, 0, 200), False, True)
        log(f"Player Start moved to the meadow edge ({len(starts)})")
        unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).save_current_level()
        unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)   # World Partition actors
        log("L_Forest: game mode override = BP_ForestHuntGameMode")
    else:
        log("L_Forest not open: game mode override not set (the project default is ForestHuntGameMode)")


main()
