"""
Unreal Editor Python: measure editor frame time and capture screenshots of the forest.

Moves the level viewport camera to a few fixed spots (eye height 1.7 m above the
landscape, plus one aerial view), waits for streaming / runtime PCG / Nanite to
settle, records the average frame time over FRAMES ticks and takes a 1920x1080
HighResShot. Screenshots land in Saved/Screenshots/ForestViews/; results in
Saved/ForestViews.json. Run in the full editor:

  UnrealEditor ForestHunt.uproject -ExecCmds="py Tools/unreal/capture_views.py" \
    "-ini:EditorSettings:[/Script/WorldPartitionEditor.WorldPartitionEditorSettings]:bShowHLODsInEditor=False"

The -ini switch hides HLODs in the editor for this run. The script loads every actor, and the
editor would otherwise draw the HLODs as well: the baked landscape HLOD then pokes through the
real landscape as flat-coloured patches. (In a game, HLODs swap out when their cell loads.)

FH_QUIT=1 quits the editor afterwards.
"""
import json
import math
import os
import time

import unreal

PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUT_DIR = os.path.join(PROJ, "Saved", "Screenshots", "ForestViews")
QUIT = os.environ.get("FH_QUIT", "0") == "1"
ONLY = [v for v in os.environ.get("FH_VIEWS", "").split(",") if v]  # e.g. FH_VIEWS=forest,meadow,river
EYE_CM = 170.0
SETTLE_S = 8.0
GROUND_TIMEOUT_S = 90.0  # max wait for runtime ground cover to finish generating at a new spot
GROUND_STABLE_S = 6.0
WARMUP_S = 90.0  # first view: let shaders compile and Nanite/textures stream before measuring
FRAMES = 120

# name, x, y, yaw, pitch, height above ground (cm), measure frame time?
# Spots picked from the masks: densest flat forest, largest flat meadow, river point 150.
VIEWS = [
    ("forest", 72400, 32000, 35, -2, EYE_CM, True),
    ("forest_2", 72400, 32000, 215, 0, EYE_CM, False),
    ("meadow", 130800, 133800, 200, -1, EYE_CM, True),
    ("meadow_edge", 130800, 133800, 20, 0, EYE_CM, False),
    ("river", -69835 + 700, 59011, None, -4, EYE_CM, True),
    ("aerial", 0, -60000, 90, -28, 45000, False),
]
NUMBER = {v[0]: i + 1 for i, v in enumerate(VIEWS)}  # file numbers stay the same when filtering
if ONLY:
    VIEWS = [v for v in VIEWS if v[0] in ONLY]
RIVER_DIR = (-69460.7 - -69835.3, 61977.8 - 59010.8)

ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def log(msg):
    unreal.log("FH: " + msg)


def landscape():
    return next(a for a in eas.get_all_level_actors() if isinstance(a, unreal.Landscape))


class Capture:
    def __init__(self):
        os.makedirs(OUT_DIR, exist_ok=True)
        # Don't throttle the editor when it isn't the foreground app (affects frame times)
        world = ues.get_editor_world()
        # Uncapped frame rate so the numbers are real frame times, not the editor's 120 fps limit.
        # The editor drops to ~3 fps when another app has focus; turn that off for this session.
        unreal.ForestLandscapeLibrary.set_throttle_when_not_foreground(False)
        for cmd in ("t.IdleWhenNotForeground 0", "t.MaxFPS 0", "r.VSync 0"):
            unreal.SystemLibrary.execute_console_command(world, cmd)
        # Runtime PCG (grass, undergrowth) only generates around a game camera; let the
        # editor viewport count as one so the ground cover shows in these shots.
        for a in eas.get_all_level_actors():
            if isinstance(a, unreal.PCGWorldActor):
                a.set_editor_property("treat_editor_viewport_as_generation_source", True)
        unreal.EditorLevelLibrary.editor_set_game_view(True)
        # The editor only loads World Partition cells near the origin; load everything so all spots are populated.
        wpl = unreal.WorldPartitionBlueprintLibrary
        guids = [d.get_editor_property("guid") for d in wpl.get_actor_descs()]
        log(f"loading {len(guids)} actors: {wpl.load_actors(guids)}")
        self.land = landscape()
        self.i = -1
        self.phase = "next"
        self.t0 = 0.0
        self.dts = []
        self.results = []
        self.handle = unreal.register_slate_post_tick_callback(self.tick)

    def place(self, view):
        name, x, y, yaw, pitch, h, _ = view
        if yaw is None:
            yaw = math.degrees(math.atan2(RIVER_DIR[1], RIVER_DIR[0]))
        ground = unreal.ForestLandscapeLibrary.get_landscape_height_at(self.land, unreal.Vector(x, y, 0))
        if ground < -1e8:
            ground = 20000.0
        loc = unreal.Vector(x, y, ground + h)
        ues.set_level_viewport_camera_info(loc, unreal.Rotator(roll=0, pitch=pitch, yaw=yaw))
        return loc, yaw

    def tick(self, dt):
        try:
            self._tick(dt)
        except Exception:
            import traceback
            unreal.log_error("FH: capture tick failed\n" + traceback.format_exc())
            self.done()

    def _tick(self, dt):
        world = ues.get_editor_world()
        if self.phase == "next":
            self.i += 1
            if self.i >= len(VIEWS):
                return self.done()
            self.loc, self.yaw = self.place(VIEWS[self.i])
            self.t0 = time.time() + (WARMUP_S if self.i == 0 else 0.0)
            self.dts = []
            self.ground_count, self.stable_since, self.last_count_t = -1, time.time(), 0.0
            self.phase = "settle"
        elif self.phase == "settle":
            # Wait out the settle time, and for shaders / textures / meshes to finish compiling.
            # Also wait until the runtime ground cover around the camera stops growing
            # (count unchanged for GROUND_STABLE_S), up to GROUND_TIMEOUT_S.
            waited = time.time() - self.t0
            if waited > SETTLE_S and unreal.ForestLandscapeLibrary.get_pending_compile_jobs() == 0:
                if time.time() - self.last_count_t >= 1.0:
                    self.last_count_t = time.time()
                    n = self.count_ground()
                    if n != self.ground_count:
                        self.ground_count, self.stable_since = n, time.time()
                if time.time() - self.stable_since < GROUND_STABLE_S and waited < SETTLE_S + GROUND_TIMEOUT_S:
                    return
                self.phase = "measure"
        elif self.phase == "measure":
            # Slate's delta time is clamped, so use the engine's own stat-unit timings.
            game, render, gpu = unreal.ForestLandscapeLibrary.get_frame_times()
            self.dts.append((dt * 1000.0, game, render, gpu))
            if len(self.dts) >= FRAMES:
                name = VIEWS[self.i][0]
                self.path = os.path.join(OUT_DIR, f"{NUMBER[name]:02d}_{name}.png")
                if os.path.exists(self.path):
                    os.remove(self.path)
                unreal.SystemLibrary.execute_console_command(world, f'HighResShot 1920x1080 filename="{self.path}"')
                avg = [round(sum(d[k] for d in self.dts) / len(self.dts), 2) for k in range(4)]
                self.results.append({"view": name, "location": [self.loc.x, self.loc.y, self.loc.z], "yaw": self.yaw,
                                     "frame_ms": avg[0], "game_ms": avg[1], "render_ms": avg[2], "gpu_ms": avg[3],
                                     "measured": VIEWS[self.i][6], "ground_instances": self.ground_count,
                                     "file": self.path})
                log(f"{name}: frame {avg[0]} ms, game {avg[1]} ms, render {avg[2]} ms, GPU {avg[3]} ms "
                    f"(avg of {len(self.dts)} frames), {self.ground_count} ground-cover instances -> {self.path}")
                self.t0 = time.time()
                self.phase = "shot"
        elif self.phase == "shot":
            # Don't move the camera until the screenshot is on disk.
            if os.path.exists(self.path) or time.time() - self.t0 > 120.0:
                if not os.path.exists(self.path):
                    unreal.log_warning(f"FH: screenshot {self.path} was not written")
                self.phase = "next"

    def count_ground(self):
        """Instances of runtime-generated ground cover (plants without collision) currently in the world.
        Runtime partition actors are transient, so ask the world rather than the editor's actor list."""
        n = 0
        world = ues.get_editor_world()
        for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.PCGPartitionActor):
            for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
                m = c.get_editor_property("static_mesh")
                if m and "/Forest/Plants/" in m.get_path_name() and \
                        c.get_collision_enabled() == unreal.CollisionEnabled.NO_COLLISION:
                    n += c.get_instance_count()
        return n

    def done(self):
        unreal.unregister_slate_post_tick_callback(self.handle)
        json.dump(self.results, open(os.path.join(PROJ, "Saved", "ForestViews.json"), "w"), indent=1)
        log("capture done")
        if QUIT:
            unreal.SystemLibrary.quit_editor()


try:
    Capture()
except Exception:
    import traceback
    unreal.log_error("FH: capture failed\n" + traceback.format_exc())
    if QUIT:
        unreal.SystemLibrary.quit_editor()
