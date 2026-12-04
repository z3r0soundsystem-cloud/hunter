"""
Unreal Editor Python: make the river read as water. Safe to re-run.

1. Water Zone resolution (below).
2. The river is only 0.5-1.5 m deep in the carved channel, so with the engine's clear default
   river material it shows almost nothing but the riverbed. MI_ForestRiver (a child of the
   engine's river material) makes it murkier and greener, like a forest stream.
3. Shape dilation cut to 3 m so the river surface doesn't flood low flat ground beside it.

The Water Zone covers the whole 4.1 km map. At the default 1024 x 1024 its water info
texture is 4 m per texel, coarser than the upstream river (4 m wide), so most of the
river surface doesn't render. 2048 gives 2 m per texel (about 32 MB of GPU memory).

Run with /Game/Maps/L_Forest open:  Tools > Execute Python Script > Tools/unreal/setup_water_zone.py
"""
import unreal

RESOLUTION = 2048

eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
zones = [a for a in eas.get_all_level_actors() if isinstance(a, unreal.WaterZone)]
if not zones:
    raise RuntimeError("No WaterZone in the open level (run create_river.py first)")
for z in zones:
    z.set_editor_property("render_target_resolution", unreal.IntPoint(RESOLUTION, RESOLUTION))
    ext = z.get_editor_property("zone_extent")
    unreal.log(f"FH: {z.get_actor_label()}: water info {RESOLUTION}^2, {ext.x / RESOLUTION / 100:.1f} m per texel")
MI_PATH = "/Game/Forest/Water/MI_ForestRiver"
PARENT = "/Water/Materials/WaterSurface/Water_Material_River"
MEL = unreal.MaterialEditingLibrary
if unreal.EditorAssetLibrary.does_asset_exist(MI_PATH):
    mi = unreal.EditorAssetLibrary.load_asset(MI_PATH)
else:
    folder, name = MI_PATH.rsplit("/", 1)
    mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.MaterialInstanceConstant,
                                                                  unreal.MaterialInstanceConstantFactoryNew())
MEL.set_material_instance_parent(mi, unreal.EditorAssetLibrary.load_asset(PARENT))
# Engine default: Absorption (10, 150, 350, 8), Scattering (1, 1, 1, 0.5), Albedo 0.85.
MEL.set_material_instance_vector_parameter_value(mi, "Absorption", unreal.LinearColor(30.0, 90.0, 260.0, 40.0))
MEL.set_material_instance_vector_parameter_value(mi, "Scattering", unreal.LinearColor(0.35, 0.45, 0.3, 3.0))
MEL.set_material_instance_vector_parameter_value(mi, "Water Albedo", unreal.LinearColor(0.55, 0.65, 0.5, 0.5))
MEL.update_material_instance(mi)
unreal.EditorAssetLibrary.save_loaded_asset(mi)
for river in [a for a in eas.get_all_level_actors() if isinstance(a, unreal.WaterBodyRiver)]:
    body = river.get_component_by_class(unreal.WaterBodyRiverComponent)
    body.set_editor_property("water_material", mi)
    # The default 41 m shape dilation lets the river surface spill over flat ground lying below the
    # water level (it flooded the meadow next to the river). 3 m is enough to close shoreline gaps.
    body.set_editor_property("shape_dilation", 300.0)
    river.modify()
    unreal.log(f"FH: {river.get_actor_label()}: water material {MI_PATH}, shape dilation 3 m")

unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)  # map too: the river is a World Partition actor
