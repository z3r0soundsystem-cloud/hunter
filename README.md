# Forest Hunt

Prototype of a realistic hunting sim in a 4 x 4 km (16 km²) forest, built in **Unreal Engine 5.8** for PC and console, playable with mouse and keyboard or a DualShock 4.

![Terrain preview](Terrain/Preview.png)

## Plan

1. **Project and terrain** (this step): UE 5.8 C++ project, World Partition landscape, generated eroded terrain with a river. See [Docs/Step1_Terrain_Setup.md](Docs/Step1_Terrain_Setup.md).
2. **Forest generation:** PCG rules for trees, undergrowth, rocks, clearings and trails, using free CC0/CC-BY assets (Sketchfab, itch.io, freegameassets.com). Licenses tracked in [CREDITS.md](CREDITS.md).
3. **Hunting core:** third-person walking that switches to first-person when aiming, rifle with bullet drop, deer AI reacting to sight, sound and wind, full DS4 support. See [Docs/Step3_Hunting.md](Docs/Step3_Hunting.md).
4. **Performance pass:** streaming, HLODs, LODs and scalability presets for PC and console.

## Layout

```
ForestHunt.uproject     project file (UE 5.8)
Source/ForestHunt/      C++ game module
Config/                 engine, input and editor settings
Terrain/                generated heightmap, masks, river spline, preview
Tools/terrain/          terrain generator (Python)
Tools/unreal/           editor Python scripts
Docs/                   setup guides per step
```
