"""
Unreal Editor Python: build the main river from Terrain/RiverSpline.csv.

Run in the editor with the forest level open:
  Tools > Execute Python Script... > Tools/unreal/create_river.py
Needs the Water and Python Editor Script plugins (both enabled in ForestHunt.uproject).

It spawns one WaterBodyRiver actor and sets its spline points from the CSV
(world-space centimetres, landscape centred on the origin). Per-point width
is applied where the engine exposes water spline metadata, otherwise set the
river width in the Details panel.
"""
import csv
import os

import unreal

CSV_PATH = os.path.join(unreal.Paths.project_dir(), "Terrain", "RiverSpline.csv")


def main():
    with open(CSV_PATH, newline="") as f:
        rows = list(csv.DictReader(f))
    if not rows:
        unreal.log_error("RiverSpline.csv is empty")
        return

    points = [unreal.Vector(float(r["X_cm"]), float(r["Y_cm"]), float(r["Z_cm"])) for r in rows]
    widths = [float(r["Width_cm"]) for r in rows]

    actor_subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    river = actor_subsystem.spawn_actor_from_class(unreal.WaterBodyRiver, points[0])
    river.set_actor_label("River_Main")

    spline = river.get_component_by_class(unreal.WaterSplineComponent)
    spline.clear_spline_points(update_spline=False)
    for p in points:
        spline.add_spline_point(p, unreal.SplineCoordinateSpace.WORLD, update_spline=False)
    spline.update_spline()

    # The width curve isn't reachable from Python, so use the C++ helper in the ForestHuntEditor module.
    if hasattr(unreal, "ForestLandscapeLibrary") and unreal.ForestLandscapeLibrary.set_river_widths(river, widths):
        unreal.log("River widths applied")
    else:
        unreal.log_warning("Could not set per-point width; set width in Details panel")

    unreal.log(f"River_Main created with {len(points)} points")


main()
