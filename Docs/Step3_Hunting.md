# Step 3: Hunting core

A playable hunter, a ballistic rifle and deer that see, hear and smell you, all in C++ (`Source/ForestHunt/…/Hunt/`). Blueprints are only thin wrappers for swapping meshes and tuning numbers.

![Third person with a herd](Screenshots/step3_01_third_person.jpg)

## What's in this step

| Part | Where |
|---|---|
| Hunter: third person ↔ first person aim, sway, breath, crouch, run | `HuntCharacter` |
| Enhanced Input for keyboard/mouse and DualShock 4 (built in code, no assets) | `HuntCharacter::BuildInput` |
| Gamepad detection (prompts switch), rumble on shot | `HuntPlayerController` |
| Rifle: 5-round magazine, bolt cycle, reload, zero at 100 m | `HuntRifleComponent` |
| Bullets with travel time and gravity, impacts, shot reports | `HuntWorldSubsystem` |
| Deer model, hit zones, blood trail | `HuntDeer` |
| Deer animation: speed-blended idle/walk/gallop, graze, death | `HuntDeerAnimInstance` |
| Re-rig and animate the Tripo deer | `Tools/blender/rerig_tripo_deer.py` |
| Import the deer into Unreal | `Tools/unreal/import_tripo_deer.py` |
| Deer brain and senses | `HuntDeerController` |
| Herds on meadows around the hunter | `HuntHerdSpawner` |
| HUD: scope/binocular masks, PlayStation prompts, ammo, breath, wind | `HuntHUD` |
| Wind, terrain masks, noise events | `HuntWorldSubsystem` |
| Assets, Blueprint wrappers, game mode, Player Start on the meadow | `Tools/unreal/setup_hunt_assets.py` |
| UE5 mannequin, rifle animations, template rifle | `Tools/assets/copy_template_content.py` |
| Downloaded rifle model import | `Tools/unreal/import_hunt_models.py` |
| Meadow and forest masks for the game | `Tools/terrain/make_gameplay_masks.py` |
| Scripted PIE test | `Tools/unreal/test_hunt_pie.py` |

## Controls

| Action | Keyboard / mouse | DualShock 4 |
|---|---|---|
| Move / look | WASD / mouse | left stick / right stick |
| Aim (hold): blends into first person | right mouse | L2 |
| Fire | left mouse | R2 |
| Reload | R | R1 |
| Crouch / stand | C or Ctrl | Circle |
| Jump | Space | Cross |
| Interact (tag a downed deer) | E | Square |
| Binoculars (hold, 8x) | B | Triangle |
| Run (hold) / hold breath while aiming | Shift | L3 (click toggles run) |
| Scope ↔ iron sights | T | D-pad up |
| Scope zoom 3x / 6x / 9x | mouse wheel | D-pad left/right |

- **Sticks:** radial dead zone 0.18 (move) and 0.12 (look), exponential response curve 2.2 on look for fine aim, look speed 170°/s yaw and 120°/s pitch, scaled down with zoom. **No aim assist.**
- **Prompts:** the HUD shows PlayStation glyphs (Cross, Circle, Square, Triangle drawn in their colours, L2/R2/R1/L3 boxes) after the last input came from a gamepad, keyboard names otherwise.
- **DualShock 4 on this Mac:** the controller is paired with this Mac over Bluetooth but was not connected while I tested, so the game saw only the keyboard ("Input devices connected at start: 1"). It still needs a hands-on check:
    1. Press the PS button so macOS connects it (System Settings → Bluetooth shows it as Connected).
    2. Play `L_Forest`. The log prints `Gamepad input received` on the first stick or button input, and the HUD prompts switch to PlayStation glyphs.
    3. Fire once to feel the rumble. UE on macOS reads the DS4 through Apple's Game Controller framework, which supports DualShock 4 rumble.

## How it works

### Hunter and camera

Walking, running and crouching are third person: a spring arm behind the right shoulder. Holding aim blends the arm length to 0 and the camera into the eye in about 0.3 s. The field of view narrows to the scope's zoom (or 55° over iron sights), the body is hidden from your own view (it still casts a shadow), and the character turns with the aim.

**Sway** comes from smooth noise. It's halved when crouched, grows with movement and after running, drops to 12% while holding breath (up to 6 s), and gets 2.5x worse for 3 s after you run out of breath. Recoil kicks the view up and settles back.

The body is the UE5 mannequin (Manny) with the Shooter variant's third-person rifle animation blueprint, copied from the engine's templates. There's no crouch animation in that set, so crouching lowers the camera and capsule but the body stays standing.

### Rifle and ballistics

- **Bullet:** 800 m/s, gravity 9.81 m/s², no air drag. Each bullet is simulated every frame in 1/240 s sub-steps, using exact constant-gravity steps and a line trace per step, so it has real travel time (0.13 s to 100 m, 0.39 s to 300 m).
- **Zero:** the rifle is zeroed at 100 m. The bullet leaves 4.5 cm below the scope's line of sight (2.5 cm for iron sights), angled up just enough to cross the line again at 100 m.
- **Drop with that zero:** −2 cm at 100 m (the muzzle sits 60 cm ahead of the eye) and about −37 cm at 300 m.
- **Magazine and timing:** 5 rounds and 20 in reserve, a 1.1 s bolt cycle, and a reload of 1 s plus 0.45 s per round.
- **Impacts:** a bullet hole decal and a dust or bark puff, on the landscape and on trees.
- **Noise:** a shot is heard up to 1.5 km away. Sound travels at 343 m/s, so a deer hears the shot when the sound reaches it: the bullet always gets there first, and a deer 400 m away reacts 1.2 s after the shot.

### Deer

![Grazing herd](Screenshots/step3_07_grazing_herd.jpg)

**Model.** The deer was generated by Dexter with Tripo AI (paid plan). Tripo's own quadruped rig was unusable:
- The right hind leg was a single bone sticking out sideways through the flank, and the whole leg was skinned to it, so that leg could never bend.
- The skeleton was imported at 1/100 scale.
- The file had no animations.

`Tools/blender/rerig_tripo_deer.py` fixes this in Blender, headless:
1. Keeps only the mesh and scales it to red deer size: 1.15 m at the shoulder, 1.7 m nose to tail.
2. Fits a new 27-bone skeleton (spine, neck, head, tail, four legs with shoulder blades) to joint positions measured from cross-sections of the mesh.
3. Skins it with automatic weights.
4. Bakes five clips: idle, graze, walk, gallop (legs by IK on a gait cycle) and death.

`HuntDeerAnimInstance` plays them without an Anim Blueprint graph:
- Idle, walk and gallop blend by ground speed, at play rates matched to the speed, sharing one gait phase so the legs stay in step while blending.
- Grazing crossfades in when the deer drops its head, and death crossfades into the fall.

If the model isn't imported, the old shape stand-in is used. The stand-in's shapes stay on as invisible hit geometry either way.

**Hit zones.** The hit zones are spheres in the body's own space: heart (8 cm) and lungs (17 cm). The bullet's path through the body decides which zone it hit:

- **Heart:** the deer bolts 10–30 m, bleeding heavily, then drops.
- **Lungs:** the same, over 30–60 m.
- **Body:** the deer is wounded, runs off and leaves a sparse blood trail.

Downed deer can be tagged (Interact), which shows the weight and the zone hit.

Each deer has a small state machine (graze, wander, alert, flee, death run, dead) and three senses:

- **Sight:** a 280° cone (200° with the head down).
    - Range is 150 m for a still hunter standing in the open. Crouching cuts it to 45%, moving raises it by up to 2.5x, and peripheral vision (beyond 60°) halves it.
    - Cover reduces it: forest density sampled along the line of sight, plus grass around a crouched hunter. Trees block the line of sight.
    - Deer notice a moving hunter about four times faster than a still one.
- **Hearing:**
    - Gunshots carry 1.5 km. A deer within 900 m flees; one further away goes on alert.
    - Footsteps carry 5 m crouched, 20 m walking and 60 m running.
- **Smell:** the wind (one direction for the whole map, slowly wandering, shown top left in the HUD) carries your scent downwind in a 40° cone, up to 150 m at 3 m/s.

Awareness builds from all three senses. At 0.35 the deer stops, lifts its head and watches. At 1.0 it flees, and its herd flees with it.

The behaviour is plain C++, not a StateTree or Behaviour Tree asset. Both need graphs authored in the editor, which scripts can't build reliably. The states map one to one onto a StateTree if one is wanted later.

**Herds:** up to 4 herds of 2–6 deer, spawned 150–600 m from the hunter where the meadow mask is above 0.45, inside the World Partition loading range. Live deer more than 1 km away are removed; dead ones stay.

## Test results

`Tools/unreal/test_hunt_pie.py` runs in PIE with normal streaming. Results go to `Saved/HuntTest/report.json`.

All checks pass (rerun on 5 December 2026 with the Tripo deer; frame times from the 4 December run).

**Ballistics.** The deer stands broadside on the meadow, the shot is aimed with no sway. "Offset" is how far the impact lands below the line of sight; "predicted" comes from the rifle's own drop formula.

| Shot | Range | Aim | Hit | Offset | Predicted | Flight | Deer |
|---|---|---|---|---|---|---|---|
| 100 m | 99.8 m | heart | **heart** | 0.0 cm | 0.0 cm | 0.124 s | dead after the death run |
| 300 m, dead on | 314.7 m | heart | missed low (ground behind) | −41.9 cm | −42.1 cm | 0.393 s | fled |
| 300 m, holdover | 299.8 m | 37 cm above the heart | **heart** | −36.7 cm | −36.9 cm | 0.374 s | dead after the death run |

**Hearing.** A grazing deer 400 m behind the hunter, out of sight: still grazing 0.5 s after the shot (the sound hasn't arrived), fleeing at 2 s. Pass.

**Frame times** in PIE, wall clock, averaged over 10 s with herds spawned:

| Spot | Frame time |
|---|---|
| Forest | 481 ms |
| Meadow | 333 ms |
| River | 1029 ms |

These are PIE numbers on this Mac and are far too slow to play. They are not a GPU fill-rate limit: rendering at half resolution changed nothing. A stat capture shows the render thread stalling in view visibility over the huge number of grass and tree instances. The same views in the editor's capture tool run at 72–108 ms. Fixing this belongs to the planned performance step (culling distances, grass density, HLOD for trees, Nanite foliage settings).

## Screenshots

| | |
|---|---|
| ![Third person with a herd](Screenshots/step3_01_third_person.jpg) Third person, a herd grazing at 40 m (into the sun) | ![Deer close](Screenshots/step3_02_deer_close.jpg) A grazing deer at 7 m |
| ![Scope](Screenshots/step3_03_aim_scope.jpg) Aiming through the scope at a deer 100 m away (9x) | ![Downed deer](Screenshots/step3_04_deer_down.jpg) The deer down after the heart shot, through the scope at 6x |
| ![Iron sights](Screenshots/step3_05_aim_iron.jpg) Over iron sights (the front post in the centre), a deer far out on the meadow | ![Running](Screenshots/step3_08_deer_running.jpg) The herd galloping off after hearing a shot |

## Known issues

- **The deer looks more like a white-tailed buck than a red deer stag** (the antler shape and the coat are what Tripo generated). The rig and animations would carry over to a better mesh: rerun the two deer scripts.
- **Deer animations are generated in code:** they're plain next to hand-made ones, the hooves slide a little when the speed falls between the clips, the head doesn't turn toward what the deer is watching, and there's no hit reaction. The death clip rolls the body over in place.
- **Deer hit geometry is still the stand-in's invisible shapes:** it matches the body but doesn't follow the animated pose (for example a grazing head).
- **PIE is very slow** (see the frame times above). This is for the performance step.
- **No crouch animation:** the template animation set has none, so the camera and capsule drop but the body stays standing.
- **PCG landscape cache:** UE warns that the PCG landscape cache isn't serialized and "will not work in non-editor modes", so runtime ground cover may be missing in a packaged build. Turn on serialization in the PCG settings before packaging.
- **Tree HLODs are always loaded** (from step 2). It works, but it costs memory.
- **Herds only spawn where the world is streamed in,** within the World Partition loading range (about 600 m here).
- **No StateTree or Behaviour Tree asset:** the deer brain is plain C++ (see Deer above).
- **The first-person rifle sits low and to the right** over iron sights instead of lining up with the eye; the sight picture is drawn by the HUD. Its placement needs hand tuning against the new model.
- **The DualShock 4 is untested on hardware:** it was not connected during my tests (see Controls).

## Rebuild

1. `python Tools/assets/copy_template_content.py` (mannequin, animations, template rifle from the engine install)
2. `python Tools/terrain/make_gameplay_masks.py`
3. Unzip the rifle download to `Downloads/hunting_rifle/`, then run `Tools/unreal/import_hunt_models.py`
4. Unzip the Tripo deer download to `Downloads/tripo_deer/`. Run `Blender -b --factory-startup --python Tools/blender/rerig_tripo_deer.py -- <the .fbx> Downloads/tripo_deer/out`, then `Tools/unreal/import_tripo_deer.py`
5. Build `ForestHuntEditor`, then run `Tools/unreal/setup_hunt_assets.py` with `L_Forest` open
6. Play. To run the scripted test: `UnrealEditor ForestHunt.uproject /Game/Maps/L_Forest -ExecCmds="py <absolute path>/Tools/unreal/test_hunt_pie.py"` (use a path without spaces, or a small wrapper script; `FH_QUIT=1` quits afterwards)
