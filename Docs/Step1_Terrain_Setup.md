# Step 1: Project and terrain setup

What's in this step:

- `ForestHunt.uproject` for **Unreal Engine 5.8**, a C++ project with PCG, Water, Enhanced Input and RawInput (DS4) enabled.
- `Tools/terrain/generate_terrain.py` generates the 4 x 4 km terrain (already run, output is in `Terrain/`).
- `Tools/unreal/create_river.py` builds the river in the editor from `Terrain/RiverSpline.csv`.

![Terrain preview](../Terrain/Preview.png)

## 1. Open the project

1. Install **Unreal Engine 5.8** from the Epic Games Launcher, and **Visual Studio 2022** with the "Game development with C++" workload.
   On a Mac, use Xcode instead of Visual Studio, and run the engine's `Build.sh` (or open the .uproject and let it build).
2. Install [Git LFS](https://git-lfs.com) (`git lfs install`), then clone the repo.
3. Right-click `ForestHunt.uproject` and choose **Generate Visual Studio project files**.
4. Double-click `ForestHunt.uproject` and click **Yes** when asked to build modules.

## 2. Create the level

1. **File → New Level → Open World**. This creates a level with World Partition enabled.
2. Delete the default landscape it adds, if any.
3. **File → Save As** `Content/Maps/L_Forest`. That's the startup map in `Config/DefaultEngine.ini`.

## 3. Import the landscape

**Scripted (recommended):** the `ForestHuntEditor` module adds `unreal.ForestLandscapeLibrary.import_forest_landscape(path, location, scale)`, which does the same as Landscape mode's Import from File, including World Partition streaming proxies. Run with the level open:

```python
import unreal, os
p = os.path.join(unreal.Paths.project_dir(), "Terrain", "Heightmap.png")
unreal.ForestLandscapeLibrary.import_forest_landscape(p, unreal.Vector(0, 0, 16499.2), unreal.Vector(100, 100, 64.45))
```

**Manual alternative:**

Open **Landscape mode (Shift+2) → Manage → New → Import from File** and use these values from `Terrain/terrain.json`:

| Setting | Value |
|---|---|
| Heightmap file | `Terrain/Heightmap.png` |
| Location | X 0, Y 0, Z **16499.2** |
| Scale | X **100**, Y **100**, Z **64.45** |
| Section Size | **63x63 Quads** |
| Sections Per Component | **2x2 Sections** |
| Number of Components | **32 x 32** |
| Overall Resolution | 4033 x 4033 |
| Enable Edit Layers | on |

Click **Import**. You get a 4032 m square landscape (16.3 km²) with 323 m of relief, the lowest point at Z = 0.


## 4. Add the river

1. Make sure the level has a **Water Zone** actor (Place Actors → search "Water Zone"), sized to cover the map.
2. **Tools → Execute Python Script…** and pick `Tools/unreal/create_river.py`.
3. A `River_Main` actor appears, following the carved riverbed (about 5.3 km, 4 m wide at the source to 14 m at the outlet).

If the script reports it couldn't set widths, select `River_Main` and set the width in the Details panel.

## 5. Masks for later steps

The `Terrain/Mask_*.png` files line up pixel for pixel with the heightmap. Step 2 uses them to drive PCG forest placement and landscape paint layers:

| Mask | Use |
|---|---|
| `Mask_ForestDensity` | tree density, 0 in meadows, river and on cliffs |
| `Mask_ConiferRatio` | conifers vs broadleaf (more conifers higher up and on north slopes) |
| `Mask_Meadow` | open clearings, good for grazing deer and long shots |
| `Mask_Rock` | cliffs and steep rock faces |
| `Mask_River` | water surface footprint |
| `Mask_Slope` | slope in degrees / 90 |

## Regenerating the terrain

Requires Python 3.10+ with `numpy`, `scipy` and `pillow`:

```
pip install numpy scipy pillow
python Tools/terrain/generate_terrain.py --seed 7          # full 4033 px, ~1-2 min
python Tools/terrain/generate_terrain.py --size 1009 --quick  # quick low-res test
```

Change `--seed` for a different map, and `--relief` for flatter or steeper terrain. If the relief changes, use the new Z scale and location from `terrain.json` when importing.
