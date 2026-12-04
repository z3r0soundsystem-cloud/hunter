# Step 2: Forest

A 4 x 4 km temperate forest generated with PCG from the step 1 terrain masks, using free CC0 assets from Poly Haven and ambientCG.

The polish pass (4 December 2026) made it greener and lusher, fixed the river, and added temperate lighting with valley fog. A follow-up fixed the HLODs, so distant trees now stay visible beyond the streaming range. See [Polish pass](#polish-pass) and [Distant trees](#distant-trees).

![Forest at eye height](Screenshots/01_forest.png)

## What's in this step

| Part | Where |
|---|---|
| Asset list, downloaders, credits | `Tools/assets/` (`polyhaven_assets.json`, `download_polyhaven.py`, `download_ambientcg.py`, `fetch_alpha_maps.py`, `update_credits.py`), `CREDITS.md` |
| Import with Nanite | `Tools/unreal/import_assets.py` |
| Paint layers and landscape material | `Tools/terrain/make_weightmaps.py`, `Tools/unreal/setup_landscape.py` |
| Forest rules (spawn masks) | `Tools/terrain/make_spawnmasks.py` |
| PCG graphs and volumes | `Tools/unreal/build_forest_pcg.py` |
| Lighting and fog | `Tools/unreal/setup_lighting.py` |
| River material and Water Zone | `Tools/unreal/setup_water_zone.py` |
| Generation, counts, screenshots | `Tools/unreal/generate_forest.py`, `Tools/unreal/capture_views.py` |
| C++ helpers used by the scripts | `Source/ForestHuntEditor` (`UForestLandscapeLibrary`) |

Every script can be re-run; each one replaces what it made before.

## Assets

45 Poly Haven assets and 1 ambientCG texture, all CC0 (see `CREDITS.md`): 2 conifers (fir, pine) with 3 variants each, 3 broadleaf "island" trees and a small tree, fir and pine saplings, dead trunks, stumps, roots and branches, ferns, nettles, shrubs, grass clumps, moss, flowers, a mossy rock set and boulders, plus 11 ground texture sets.

- Meshes are imported into `Content/Forest/{Trees,Plants,Rocks}/<asset>/` with **Nanite on**. Trees and plants use **Preserve Area** (keeps thin leaf cards from thinning out with distance); rocks and dead wood use the default. 5.8's Nanite voxel foliage (`Voxelize`) was tried first: without `r.Nanite.Foliage=1` the leaves don't draw at all, and with it the masked leaf cards drew as solid triangles on this Mac, so it isn't used for now.
- Poly Haven has no CC0 spruce, beech, oak or birch. Species variety comes from mesh variants plus random scale and rotation. A specific spruce or birch later would need a paid or account-gated pack.
- Poly Haven's glTF files point leaves and twigs at JPG colour maps with no alpha, and mark them translucent, which Nanite can't draw (the trees came out bare). `fetch_alpha_maps.py` downloads the separate leaf/twig opacity maps and packs them into the colour map's alpha; `import_assets.py` then switches those materials to alpha-masked.
- The downloads (2.5 GB) go to `Downloads/`, which is gitignored. Run `python Tools/assets/download_polyhaven.py` and `python Tools/assets/download_ambientcg.py` to fetch them again.

## Landscape

`make_weightmaps.py` turns the terrain masks into five paint layers that add up to 255 at every pixel:

| Layer | Source | Share of the map |
|---|---|---|
| ForestFloor | `Mask_ForestDensity` | 75% |
| Grass | `Mask_Meadow` plus flat open ground | 18% |
| Dirt | open ground on 20-35° slopes | 6% |
| Rock | `Mask_Rock` | 0.2% |
| Mud | river plus 6 m, soft edge | 0.5% |

`setup_landscape.py` imports them with `ImportLandscapeWeightmaps` (C++), then builds `M_ForestLandscape`: a weight-blended layer per paint layer, each with its own colour tint.

| Layer | Texture | Tint |
|---|---|---|
| ForestFloor | Poly Haven `forrest_ground_01` (grass, moss and litter) | slightly greener |
| Grass | ambientCG `Grass004` | none |
| Dirt | Poly Haven `forest_leaves_02` (leaf litter with moss) | slightly greener |
| Rock | Poly Haven `mossy_rock` | none |
| Mud | Poly Haven `mud_forest` | none |

 Colour fades from near tiling (2.5-4 m) to far tiling (12-20 m) between 15 and 60 m to hide repetition, and normals flatten with distance. All samplers are shared, so the material stays under the 16-sampler limit.

## Forest rules

`make_spawnmasks.py` bakes the rules into two RGBA textures, so the PCG graph only reads one channel per category:

- **Spawn_Trees:** R conifers (density x conifer ratio), G broadleaf, B saplings (forest edges and young growth), A dead wood.
- **Spawn_Ground:** R undergrowth, G meadow grass and plants, B riverbanks (2-12 m from the water), A rocks (rock mask plus boulder fields).
- Everything is zero on the river plus a 3 m buffer, on slopes over 40°, and on bare rock. Low-frequency noise clusters trees into stands.

## PCG

`build_forest_pcg.py` creates two graphs and two partitioned PCG volumes covering the map. Each category is one chain:

`Get Landscape Data → HiGen grid → Surface Sampler → ∩ spawn-mask channel → To Point → random thin → Self Pruning (spacing) → Transform (scale, yaw, small tilt, sink) → Static Mesh Spawner`

| Graph | Categories | Grid | Generation |
|---|---|---|---|
| `PCG_ForestTrees` | conifers, broadleaf, saplings, dead wood, rocks | 256 m | in the editor, saved with the level |
| `PCG_ForestGround` | undergrowth, meadow, riverbank | 64 m | at runtime around the player, cull 25-40 m, no collision, no dynamic shadows |

Saplings and dead wood don't cast dynamic shadows either: they're small and mostly under the canopy.

Tweak the numbers in the `TREES` and `GROUND` tables at the top of the script, run it, then regenerate.

### Generate the whole map

In the editor's World Partition, only cells near the origin are loaded, so the volume's Generate button only fills those. To fill the whole map:

```
UnrealEditor-Cmd ForestHunt.uproject /Game/Maps/L_Forest -run=WorldPartitionBuilderCommandlet \
  -Builder=PCGWorldPartitionBuilder -IncludeGraphNames=PCG_ForestTrees -GenerateComponentEditingModeNormal \
  -AllowCommandletRendering -SCCProvider=None
```

This takes 1 to 9 minutes on an M1 Pro, depending on what is cached.

## Result

Generated on 4 December 2026 with the world builder over all 256 cells (every cell has instances).

### Instances (saved with the level, `PCG_ForestTrees`)

| Type | Instances |
|---|---|
| Conifers (fir, pine) | 172,448 |
| Broadleaf (island trees, small tree) | 231,004 |
| Saplings | 0 |
| Dead wood, stumps, roots | 6,448 |
| Rocks and boulders | 11,912 |
| **Total** | **421,812** |

That's about 250 trees per hectare on average, denser in the forest stands and close to none on meadows and the river. Ground cover (`PCG_ForestGround`) is generated at runtime around the camera, so it has no saved count.

To check that the forest follows the rules, I compared about 64,000 tree positions and 10,500 rock positions with the masks. Trees avoid meadows: the meadow mask averages 0.08 under trees against 0.18 over the whole map. Rocks sit on the rock mask: 0.43 under rocks against 0.03 over the map.

### Editor frame time

Measured in the editor on the Mac that built this (Apple M1 Pro, Metal, Lumen + virtual shadow maps, game view, 1920 x 1080 viewport). Each number is the average wall-clock frame time over 120 frames, after shaders finished compiling and the runtime ground cover around the camera stopped growing. Before = end of step 2, after = this polish pass, same spots and same script:

| Spot | Location (cm) | Before | After | Ground-cover instances (after) |
|---|---|---|---|---|
| Forest | 72400, 32000 | 72 ms | 72 ms | 16,500 |
| Meadow | 130800, 133800 | 116 ms | 119 ms | 103,000 |
| River | -69135, 59011 | 82 ms | 82 ms | 30,800 |

After the meadow change in the distant-trees follow-up (bigger, less regular grass clumps, 4.5 per m²), the meadow spot measured 108 ms with about 147,000 ground-cover instances; the other spots didn't change. The meadow screenshots above are from that run.

Frame time stayed flat while the ground cover got much denser (the meadow now has about 100,000 grass instances around the camera). Turning off dynamic shadows for saplings and dead wood and the shorter ground-cover cull didn't make the views faster, so the cost is mostly elsewhere.

What I learned about where the time goes, and what didn't work:

- **`ProfileGPU` returns empty or zero timings on Metal** in this editor, so there's no per-pass breakdown. The engine's own GPU frame time is also unreliable here (it jumps between 40 and 2,000 ms for the same view), so only wall-clock frame time is quoted.
- **Switching settings in a running editor is too noisy to measure.** I tried turning off shadows, foliage, Lumen and screen percentage one at a time. Each switch recompiles shaders and the "same" baseline moved from 236 to 333 ms within one run. The one clear signal: scalability 1 (medium) for everything was the cheapest setting (216 ms in that run), so the next step is a medium-scalability profile for consoles.
- The remaining levers are profiling in a packaged build on target hardware (Unreal Insights, or Xcode's Metal capture on this Mac), a cheaper shadow setup for the trees (virtual shadow map cost scales with Nanite foliage), and Lumen settings per platform.

### Screenshots

| | |
|---|---|
| ![Forest](Screenshots/01_forest.png) | ![Forest, other way](Screenshots/02_forest_2.png) |
| ![Meadow](Screenshots/03_meadow.png) | ![Meadow edge](Screenshots/04_meadow_edge.png) |
| ![River](Screenshots/05_river.png) | ![Aerial](Screenshots/06_aerial.png) |

Captured with `Tools/unreal/capture_views.py` (6 fixed views, eye height 1.7 m, plus one aerial). Run it with HLODs hidden in the editor (see the command at the top of the script): the script loads every actor, and otherwise the editor draws the baked landscape HLOD on top of the real landscape, which shows as flat-coloured patches.

### Known issues

- **Tree HLODs are always loaded.** The level's HLOD setup puts all HLOD actors in a persistent partition, so the 256 tree HLOD actors (instanced copies of every tree, rock and plant mesh) stay in memory for the whole game. It's fine at this map size; on a bigger map they should go into a grid partition with their own loading range.
- **Distant trees look thin from high up.** In the aerial view (450 m up) the trees read as trunks: Nanite thins out the small leaf cards at that distance. Impostors (billboards) in the HLOD layer would fix it; at eye height it isn't visible.
- **Still far from a console budget.** See the frame times above.
- **Species.** There's no CC0 spruce, beech, oak or birch on Poly Haven (see Assets).
- **Ground cover runs on the CPU.** The surface sampler has no GPU path, so runtime grass is generated on the CPU.
- **Grass clumps are small.** Poly Haven's grass clumps are thin sprigs about 30 cm across, so the meadow now uses them at 1.2 to 2.8 times their size and 4.5 points per m² with a 16 cm minimum spacing, which gives fuller, less regular clumps. A denser grass card asset would look fuller for less cost.

## Polish pass

What changed, and the script that does it (all can be re-run):

| Change | Script |
|---|---|
| Green ground: Poly Haven `forrest_ground_01` for the forest floor, ambientCG `Grass004` for meadows, `forest_leaves_02` for dirt, per-layer tint | `download_ambientcg.py`, `import_assets.py`, `setup_landscape.py` |
| Denser ground cover: undergrowth 0.35, meadow 3, riverbank 1.2 points per m², bigger grass; cull 25-40 m | `build_forest_pcg.py` (`GROUND` table) |
| No dynamic shadows for saplings and dead wood | `build_forest_pcg.py` |
| Distant trees: `HLOD_ForestTrees` (Instancing) on the tree volume, added to the level's HLOD setup, then the HLOD build (see [Distant trees](#distant-trees)) | `build_forest_pcg.py`, `ForestLandscapeLibrary` and the command below |
| Lighting: lower, warmer sun, real-time sky light, height fog with a denser valley layer, post-process volume with an exposure range, softer contrast and a little more saturation | `setup_lighting.py` |
| River: a murkier, greener material and a 3 m shape dilation (was 41 m) | `setup_water_zone.py` |

**Why the river didn't show:** it was rendering, but it's only 0.5 to 1.5 m deep and the engine's default river material is very clear, so all you saw was the riverbed. `MI_ForestRiver` raises absorption and scattering so it reads as a forest stream. The default shape dilation (41 m each side) also let the river surface spread over nearby low ground, so it's now 3 m.

### Build HLODs

Run after generating the trees (the HLOD layer comes from the PCG volume):

```
UnrealEditor-Cmd ForestHunt.uproject /Game/Maps/L_Forest -run=WorldPartitionBuilderCommandlet \
  -Builder=WorldPartitionHLODsBuilder -AllowCommandletRendering -SCCProvider=None
```

About 2 minutes on an M1 Pro. It builds 513 HLOD actors: 256 `HLOD_ForestTrees` actors with instanced trees, rocks and plants, and 257 with a simplified landscape.

### Distant trees

**Why the trees had no HLODs:** `L_Forest` uses the newer World Partition runtime hash (`WorldPartitionRuntimeHashSet`). With it, the HLOD builder only builds the HLOD layers listed in the level's HLOD setup, and that list only held the landscape layer, so the tree layer on the partition actors was ignored. `build_forest_pcg.py` now adds `HLOD_ForestTrees` to that list. Python can't reach these settings, so a small C++ helper does it (`ForestLandscapeLibrary.AddHLODLayerToRuntimePartitions`; `DescribeRuntimePartitions` prints the setup).

**Check in Play In Editor:** `Tools/unreal/capture_pie_hlod.py` starts PIE with normal game streaming (768 m loading range), moves the player to an aerial and a horizon spot, and takes each shot with HLODs on and off (`wp.Runtime.HLOD`):

```
UnrealEditor ForestHunt.uproject /Game/Maps/L_Forest -ExecCmds="py Tools/unreal/capture_pie_hlod.py"
```

| HLOD on | HLOD off |
|---|---|
| ![HLOD on](Screenshots/hlod_aerial_on.png) | ![HLOD off](Screenshots/hlod_aerial_off.png) |

With HLODs on, the trees reach the map edge; with them off, only the loaded ring around the player has trees. At eye height on the meadow the two look nearly the same, because everything in view is inside the loading range.

## Rebuild from scratch

1. `python Tools/assets/download_polyhaven.py` (2.4 GB), `python Tools/assets/download_ambientcg.py`, then `python Tools/assets/fetch_alpha_maps.py`
2. `python Tools/terrain/make_weightmaps.py` and `python Tools/terrain/make_spawnmasks.py`
3. In the editor, with `L_Forest` open, run `Tools/unreal/import_assets.py`, then `setup_landscape.py`, `build_forest_pcg.py`, `setup_lighting.py` and `setup_water_zone.py` (Tools > Execute Python Script).
4. Generate with the world builder command above, then build the HLODs.
