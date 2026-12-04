"""
Unreal Editor Python: build the forest PCG graphs and volumes. Safe to re-run.

  PCG_ForestTrees   conifers, broadleaf, saplings, dead wood, rocks
                    hierarchical grid 256 m, generated in the editor and saved
  PCG_ForestGround  forest undergrowth, meadow grass and plants, riverbank plants
                    hierarchical grid 64 m, generated at runtime with cull distances

Each category is one chain:
  Get Landscape Data -> HiGen grid -> Surface Sampler -> x spawn mask channel -> To Point -> random thin
            -> Self Pruning (spacing) -> Transform (scale/yaw/sink) -> Static Mesh Spawner

The rules for where things grow are baked into Terrain/Spawn_Trees.png and
Terrain/Spawn_Ground.png by Tools/terrain/make_spawnmasks.py; this script imports
them as textures mapped onto the landscape (origin-centred, 4032 m square).

Meshes are found by folder: every StaticMesh under /Game/Forest/<Folder>/<asset_id>/
(see import_assets.py). Missing assets are skipped with a warning.

Run with /Game/Maps/L_Forest open. Then generate PCG_ForestTrees_Volume
(Generate button, or generate_forest.py headless).
"""
import os

import unreal

PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
TERRAIN = os.path.join(PROJ, "Terrain")
PCG_DIR = "/Game/Forest/PCG"
MASK_DIR = "/Game/Forest/Masks"
WORLD_SIZE_CM = 403200.0

R, G, B, A = (unreal.PCGTextureColorChannel.RED, unreal.PCGTextureColorChannel.GREEN,
              unreal.PCGTextureColorChannel.BLUE, unreal.PCGTextureColorChannel.ALPHA)

# name, mask, channel, points per m2 before thinning, spacing (cm, pruning radius),
# scale min/max, sink (cm), [(folder/asset_id, weight)], cull start/end (cm, 0 = never)
TREES = [
    ("Conifers", "Spawn_Trees", R, 1 / 16.0, 300, (0.75, 1.3), 20,
     [("Trees/fir_tree_01", 3), ("Trees/pine_tree_01", 2)], (0, 0)),
    ("Broadleaf", "Spawn_Trees", G, 1 / 16.0, 350, (0.8, 1.25), 20,
     [("Trees/island_tree_01", 2), ("Trees/island_tree_02", 2), ("Trees/island_tree_03", 2), ("Trees/tree_small_02", 1)], (0, 0)),
    ("Saplings", "Spawn_Trees", B, 1 / 60.0, 150, (0.6, 1.4), 5,
     [("Trees/fir_sapling", 3), ("Trees/fir_sapling_medium", 2), ("Trees/pine_sapling_small", 3), ("Trees/pine_sapling_medium", 1)],
     (8000, 15000)),
    ("DeadWood", "Spawn_Trees", A, 1 / 900.0, 600, (0.8, 1.2), 10,
     [("Trees/dead_tree_trunk", 2), ("Trees/dead_tree_trunk_02", 2), ("Trees/tree_stump_01", 3), ("Trees/tree_stump_02", 3),
      ("Plants/dry_branches_medium_01", 2), ("Plants/pine_roots", 1), ("Plants/root_cluster_01", 1)], (10000, 20000)),
    ("Rocks", "Spawn_Ground", A, 1 / 30.0, 400, (0.6, 2.2), 30,
     [("Rocks/rock_moss_set_01", 3), ("Rocks/rock_moss_set_02", 3), ("Rocks/boulder_01", 1), ("Rocks/rock_07", 2),
      ("Rocks/rock_09", 2), ("Rocks/stone_01", 2)], (15000, 30000)),
]
GROUND = [
    # Denser cover under the trees: ferns, nettles, moss, shrubs. Short cull distances keep it cheap.
    ("Undergrowth", "Spawn_Ground", R, 0.35, 70, (0.7, 1.3), 2,
     [("Plants/fern_02", 5), ("Plants/nettle_plant", 2), ("Plants/moss_01", 4), ("Plants/celandine_01", 1),
      ("Plants/weed_plant_02", 1), ("Plants/shrub_01", 0.5), ("Plants/shrub_02", 0.5)],
     (2500, 4000)),
    # Poly Haven's grass clumps are small, thin sprigs, so meadows need them big and dense to read as grass.
    # A wide scale range and a small pruning radius keep it from looking planted in rows.
    ("Meadow", "Spawn_Ground", G, 4.5, 16, (1.2, 2.8), 1,
     [("Plants/grass_medium_01", 8), ("Plants/grass_medium_02", 8), ("Plants/dandelion_01", 1), ("Plants/celandine_01", 1)],
     (2500, 4000)),
    ("Riverbank", "Spawn_Ground", B, 1.2, 35, (1.0, 1.8), 2,
     [("Plants/fern_02", 4), ("Plants/grass_medium_02", 5), ("Plants/grass_medium_01", 3), ("Plants/weed_plant_02", 2),
      ("Plants/shrub_03", 1), ("Plants/nettle_plant", 1)], (2500, 4000)),
]

# Saved (not runtime) categories that skip dynamic shadows: small and under the canopy anyway,
# and every shadow-casting instance costs virtual shadow map pages.
NO_DYNAMIC_SHADOW = {"Saplings", "DeadWood"}

eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
asset_tools = unreal.AssetToolsHelpers.get_asset_tools()
registry = unreal.AssetRegistryHelpers.get_asset_registry()


def log(msg):
    unreal.log("FH: " + msg)


def import_mask(name):
    """Import Terrain/<name>.png as a linear, uncompressed texture PCG can read on the CPU."""
    task = unreal.AssetImportTask()
    task.filename = os.path.join(TERRAIN, f"{name}.png")
    task.destination_path = MASK_DIR
    task.destination_name = f"T_{name}"
    task.replace_existing = True
    task.automated = True
    task.save = False
    asset_tools.import_asset_tasks([task])
    tex = unreal.EditorAssetLibrary.load_asset(f"{MASK_DIR}/T_{name}")
    tex.set_editor_property("srgb", False)
    tex.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_VECTOR_DISPLACEMENTMAP)
    tex.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    tex.set_editor_property("never_stream", True)
    unreal.EditorAssetLibrary.save_loaded_asset(tex)
    return tex


def meshes_in(folder):
    path = f"/Game/Forest/{folder}"
    found = registry.get_assets_by_path(path, recursive=True)
    return [a.get_asset() for a in found if str(a.asset_class_path.asset_name) == "StaticMesh"]


def new_graph(name):
    path = f"{PCG_DIR}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    return asset_tools.create_asset(name, PCG_DIR, unreal.PCGGraph, unreal.PCGGraphFactory())


def add(graph, cls, **props):
    node, settings = graph.add_node_of_type(cls)
    for k, v in props.items():
        settings.set_editor_property(k, v)
    return node, settings


def add_chain(graph, spec, grid, masks, runtime):
    name, mask, channel, ppm2, spacing, (smin, smax), sink, mesh_list, (cull0, cull1) = spec
    entries = []
    for folder, weight in mesh_list:
        ms = meshes_in(folder)
        if not ms:
            unreal.log_warning(f"FH: {name}: no meshes in /Game/Forest/{folder}, skipped")
            continue
        for m in ms:
            e = unreal.PCGMeshSelectorWeightedEntry()
            d = e.get_editor_property("descriptor")
            d.set_editor_property("static_mesh", m)
            d.set_editor_property("instance_start_cull_distance", cull0)
            d.set_editor_property("instance_end_cull_distance", cull1)
            if name in NO_DYNAMIC_SHADOW:
                d.set_editor_property("cast_dynamic_shadow", False)
            if runtime:
                # Small plants: no collision, no dynamic shadows (cheap on console)
                d.set_editor_property("cast_shadow", True)
                d.set_editor_property("cast_dynamic_shadow", False)
                bi = d.get_editor_property("body_instance")
                bi.set_editor_property("collision_enabled", unreal.CollisionEnabled.NO_COLLISION)
                d.set_editor_property("body_instance", bi)
            e.set_editor_property("descriptor", d)
            e.set_editor_property("weight", max(1, int(round(weight * 10 / len(ms)))))
            entries.append(e)
    if not entries:
        unreal.log_warning(f"FH: {name}: nothing to spawn, chain not built")
        return 0

    hig, _ = add(graph, unreal.PCGHiGenGridSizeSettings, hi_gen_grid_size=grid)
    smp, _ = add(graph, unreal.PCGSurfaceSamplerSettings, points_per_squared_meter=ppm2,
                 point_extents=unreal.Vector(spacing / 2.0, spacing / 2.0, 100.0), looseness=1.0)
    tex, _ = add(graph, unreal.PCGTextureSamplerSettings, texture=masks[mask], color_channel=channel,
                 # The texture spans -1..1 of this transform, so the scale is the half-size of the map.
                 # (A full-size scale stretches the masks to twice the map and the forest ignores them.)
                 transform=unreal.Transform(scale=unreal.Vector(WORLD_SIZE_CM / 2.0, WORLD_SIZE_CM / 2.0, 1.0)),
                 use_absolute_transform=True)
    isect, _ = add(graph, unreal.PCGInnerIntersectionSettings)
    topts, _ = add(graph, unreal.PCGCollapseSettings)  # "To Point": intersection data -> points
    noise, ns = add(graph, unreal.PCGAttributeNoiseSettings, mode=unreal.PCGAttributeNoiseMode.MULTIPLY,
                    noise_min=0.0, noise_max=1.0)
    flt, _ = add(graph, unreal.PCGDensityFilterSettings, lower_bound=0.12, upper_bound=1.0)
    prune, _ = add(graph, unreal.PCGSelfPruningSettings)
    xf, _ = add(graph, unreal.PCGTransformPointsSettings,
                offset_min=unreal.Vector(0, 0, -sink), offset_max=unreal.Vector(0, 0, 0),
                rotation_min=unreal.Rotator(-3, -3, 0), rotation_max=unreal.Rotator(3, 3, 360),
                scale_min=unreal.Vector(smin, smin, smin), scale_max=unreal.Vector(smax, smax, smax), uniform_scale=True)
    spawn, ss = add(graph, unreal.PCGStaticMeshSpawnerSettings)
    ss.mesh_selector_parameters.set_editor_property("mesh_entries", entries)

    land, _ = add(graph, unreal.PCGGetLandscapeSettings)
    graph.add_edge(land, "Out", hig, "In")
    graph.add_edge(hig, "Out", smp, "Surface")
    graph.add_edge(smp, "Out", isect, "In")
    graph.add_edge(tex, "Out", isect, "In")
    graph.add_edge(isect, "Out", topts, "In")
    graph.add_edge(topts, "Out", noise, "In")
    graph.add_edge(noise, "Out", flt, "In")
    graph.add_edge(flt, "Out", prune, "In")
    graph.add_edge(prune, "Out", xf, "In")
    graph.add_edge(xf, "Out", spawn, "In")
    log(f"{name}: chain built with {len(entries)} meshes")
    return len(entries)


def build(graph_name, specs, grid, masks, runtime):
    graph = new_graph(graph_name)
    graph.set_editor_property("use_hierarchical_generation", True)
    built = sum(1 for s in specs if add_chain(graph, s, grid, masks, runtime))
    unreal.EditorAssetLibrary.save_loaded_asset(graph)
    log(f"{graph_name}: {built}/{len(specs)} categories")
    return graph


HLOD_LAYER = "/Game/Forest/HLOD/HLOD_ForestTrees"


def hlod_layer():
    """World Partition HLOD layer for the saved trees: past the main grid's loading range (768 m)
    the trees stay on screen as Nanite instances (Instancing).

    This world uses the runtime hash set, which only builds HLODs for the layers its HLOD setups
    list, so the layer is also added to them (C++ helper; Python can't reach that setting). Its
    HLOD setup is persistent: the tree HLODs are always loaded."""
    if unreal.EditorAssetLibrary.does_asset_exist(HLOD_LAYER):
        layer = unreal.EditorAssetLibrary.load_asset(HLOD_LAYER)
    else:
        folder, name = HLOD_LAYER.rsplit("/", 1)
        layer = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.HLODLayer, unreal.HLODLayerFactory())
    layer.set_editor_property("layer_type", unreal.HLODLayerType.INSTANCING)
    unreal.EditorAssetLibrary.save_loaded_asset(layer)
    added = unreal.ForestLandscapeLibrary.add_hlod_layer_to_runtime_partitions(layer, 0)
    log(f"HLOD layer {HLOD_LAYER}: added to {added} HLOD setup(s)")
    return layer


def volume(label, graph, runtime):
    for a in eas.get_all_level_actors():
        if a.get_actor_label() == label:
            old = a.get_component_by_class(unreal.PCGComponent)
            if old:
                old.cleanup_local(True)  # remove what it generated before replacing it
            eas.destroy_actor(a)
    v = eas.spawn_actor_from_class(unreal.PCGVolume, unreal.Vector(0, 0, 16000))
    v.set_actor_label(label)
    # Scale the default brush (whatever its size) to cover the 4032 m map and 400 m of height.
    # The volume factory applies PCG's default VolumeScale on spawn, so divide it out to get the brush size.
    _, ext = v.get_actor_bounds(False)
    s0 = v.get_actor_scale3d()
    half = unreal.Vector(ext.x / s0.x, ext.y / s0.y, ext.z / s0.z)
    v.set_actor_scale3d(unreal.Vector(WORLD_SIZE_CM / 2.0 / half.x, WORLD_SIZE_CM / 2.0 / half.y, 20000.0 / half.z))
    s3 = v.get_actor_scale3d()
    log(f"{label}: brush half size {half.x:.1f} cm, scale {s3.x:.1f}, covers +-{half.x * s3.x:.0f} cm")
    c = v.get_component_by_class(unreal.PCGComponent)
    c.set_graph(graph)
    c.set_editor_property("is_component_partitioned", True)
    if runtime:
        c.set_editor_property("generation_trigger", unreal.PCGComponentGenerationTrigger.GENERATE_AT_RUNTIME)
    else:
        c.set_editor_property("generation_trigger", unreal.PCGComponentGenerationTrigger.GENERATE_ON_DEMAND)
    if not runtime:
        # Partition actors inherit the volume's HLOD layer; runtime-generated actors can't have one.
        v.set_editor_property("hlod_layer", hlod_layer())
    log(f"{label}: volume placed, partitioned, {'runtime' if runtime else 'on demand'}")
    return v


def main():
    masks = {n: import_mask(n) for n in ("Spawn_Trees", "Spawn_Ground")}
    trees = build("PCG_ForestTrees", TREES, unreal.PCGHiGenGrid.GRID256, masks, runtime=False)
    ground = build("PCG_ForestGround", GROUND, unreal.PCGHiGenGrid.GRID64, masks, runtime=True)
    volume("PCG_ForestTrees_Volume", trees, runtime=False)
    volume("PCG_ForestGround_Volume", ground, runtime=True)


main()
