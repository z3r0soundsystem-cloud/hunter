"""
Unreal Editor Python: size the Water Zone's water info texture for the river. Safe to re-run.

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
unreal.EditorLoadingAndSavingUtils.save_dirty_packages(False, True)
