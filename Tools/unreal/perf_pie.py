"""
Unreal Editor Python: frame-time benchmark in Play In Editor (normal World Partition streaming).

  UnrealEditor ForestHunt.uproject /Game/Maps/L_Forest -ExecCmds="py <abs path>/Tools/unreal/perf_pie.py"

For each spot (forest, meadow, river) it places the hunter, waits for streaming and the runtime
ground cover, then records frames:
  - wall-clock frame time (the engine clamps its own delta on slow frames),
  - a CSV profile (csvprofile) with game, render, RHI and GPU thread times per frame,
for the baseline and for each A/B variant (a set of console variables applied, measured, reverted).
Then a moving run: the hunter runs 120 m from the meadow into the forest.

Environment:
  FH_PERF_TAG       name for this run (report file and screenshots), default "run"
  FH_PERF_VARIANTS  JSON list of [name, {cvar: value}, optional {cvar: revert value}] to A/B at
                    each spot (default: none). Show flags need the revert value given.
  FH_PERF_SPOTS     comma list of spot names to run (default: all)
  FH_STREAM_WAIT    seconds to wait after a teleport (default 45)
  FH_PERF_FRAMES    frames per measurement (default 150)
  FH_QUIT=1         quit the editor afterwards

Writes Saved/Perf/<tag>.json, CSV files in Saved/Profiling/CSV, screenshots in Saved/Perf/<tag>/.
"""
import glob
import json
import os
import time

import unreal

PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
TAG = os.environ.get("FH_PERF_TAG", "run")
OUT = os.path.join(PROJ, "Saved", "Perf")
SHOTS = os.path.join(OUT, TAG)
CSV_DIR = os.path.join(PROJ, "Saved", "Profiling", "CSV")
QUIT = os.environ.get("FH_QUIT", "0") == "1"
STREAM_WAIT_S = float(os.environ.get("FH_STREAM_WAIT", "45"))
FRAMES = int(os.environ.get("FH_PERF_FRAMES", "150"))
SETTLE_S = float(os.environ.get("FH_PERF_SETTLE", "4"))  # after applying a variant
VARIANTS = json.loads(os.environ.get("FH_PERF_VARIANTS", "[]"))
SPOTS = [  # (name, (x, y, ground z), view yaw); same spots as the step 2 and 3 tables
    ("forest", (72400.0, 32000.0, 13796.0), 35.0),
    ("meadow", (130800.0, 133800.0, 8246.0), 200.0),
    ("river", (-69135.0, 59011.0, 7070.0), 82.0),
]
ONLY = [s for s in os.environ.get("FH_PERF_SPOTS", "").split(",") if s]
if ONLY:
    SPOTS = [s for s in SPOTS if s[0] in ONLY]
RUN_FROM, RUN_YAW, RUN_S = (129500.0, 135500.0, 8286.0), 200.0, 25.0

les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)


def log(msg):
    unreal.log("PERF: " + msg)


def v(x, y, z=0.0):
    return unreal.Vector(x, y, z)


class Perf:
    def __init__(self):
        os.makedirs(SHOTS, exist_ok=True)
        unreal.ForestLandscapeLibrary.set_throttle_when_not_foreground(False)
        self.report = {"tag": TAG, "frames": FRAMES, "spots": {}, "run": {}}
        self.gen = self.script()
        self.wait_until = time.time() + 5
        self.wait_cond = None
        self.frames = None
        self.last = None
        self.running = None
        self.finished = False
        self.handle = unreal.register_slate_post_tick_callback(self.tick)

    def tick(self, dt):
        now_w = time.perf_counter()
        if self.frames is not None and self.last is not None:
            self.frames.append(now_w - self.last)
        self.last = now_w
        if self.running:
            self.running()
        if self.finished:
            return
        try:
            now = time.time()
            if now < self.wait_until:
                return
            if self.wait_cond is not None:
                cond, deadline = self.wait_cond
                if not cond() and now < deadline:
                    return
                self.wait_cond = None
            step = next(self.gen)
            if isinstance(step, (int, float)):
                self.wait_until = now + step
            elif isinstance(step, tuple):
                self.wait_cond = (step[0], now + step[1])
        except StopIteration:
            self.finish()
        except Exception:
            import traceback
            unreal.log_error("PERF: failed\n" + traceback.format_exc())
            self.report["error"] = traceback.format_exc()
            self.finish()

    def finish(self):
        if self.finished:
            return
        self.finished = True
        self.running = None
        with open(os.path.join(OUT, TAG + ".json"), "w") as f:
            json.dump(self.report, f, indent=2)
        log("report -> " + os.path.join(OUT, TAG + ".json"))
        les.editor_request_end_play()

        def later(dt, t0=time.time()):
            if time.time() - t0 > 4:
                unreal.unregister_slate_post_tick_callback(self.later_handle)
                if QUIT:
                    unreal.SystemLibrary.quit_editor()
        self.later_handle = unreal.register_slate_post_tick_callback(later)
        unreal.unregister_slate_post_tick_callback(self.handle)

    @property
    def world(self):
        return ues.get_game_world()

    def pc(self):
        return unreal.GameplayStatics.get_player_controller(self.world, 0)

    def cmd(self, c):
        unreal.SystemLibrary.execute_console_command(self.world, c, self.pc())

    def hunter(self):
        return unreal.GameplayStatics.get_player_pawn(self.world, 0)

    def teleport(self, xyz, yaw):
        h = self.hunter()
        if h is None:   # the pawn can be lost (e.g. fell out of the world while cells streamed)
            log("no pawn, restarting the player")
            unreal.GameplayStatics.get_game_mode(self.world).restart_player(self.pc())
            yield 2
            h = self.hunter()
        h.set_editor_property("bTestNoSway", True)
        h.test_teleport(unreal.Vector2D(xyz[0], xyz[1]), yaw, xyz[2])
        yield 1
        yield (lambda: not h.is_waiting_for_ground(), 300)

    def measure(self, label):
        """Record FRAMES frames: wall clock + a CSV profile. Returns a summary dict."""
        before = set(glob.glob(os.path.join(CSV_DIR, "*.csv")))
        self.cmd("csvprofile start")
        self.frames = []
        yield (lambda: len(self.frames) >= FRAMES, 900)
        ft = sorted(self.frames[-FRAMES:])
        self.frames = None
        self.cmd("csvprofile stop")
        yield (lambda: set(glob.glob(os.path.join(CSV_DIR, "*.csv"))) - before, 30)
        new = sorted(set(glob.glob(os.path.join(CSV_DIR, "*.csv"))) - before)
        yield 3   # the profiler writes the file on a worker thread; let it finish
        res = {"wall_ms": round(1000 * sum(ft) / len(ft), 1),
               "wall_p50_ms": round(1000 * ft[len(ft) // 2], 1),
               "wall_p95_ms": round(1000 * ft[int(len(ft) * 0.95)], 1),
               "csv": os.path.basename(new[-1]) if new else None}
        res.update(csv_summary(new[-1]) if new else {})
        h = self.hunter()
        try:
            vs = unreal.WidgetLayoutLibrary.get_viewport_size(self.world)
            res["viewport"] = [round(vs.x), round(vs.y)]
            res["screen_pct"] = unreal.SystemLibrary.get_console_variable_float_value("r.ScreenPercentage")
        except Exception as e:
            res["viewport"] = str(e)
        res["pawn"] = [round(c) for c in h.get_actor_location().to_tuple()] if h else None
        log(f"{label}: {json.dumps(res)}")
        return res

    def set_ism_cull(self, end_cm, ground=False):
        """Pseudo-cvars "@cull" / "@groundcull": give every instanced mesh component with no end cull
        distance (the trees), or with a short one (ground cover, <= 50 m), an end cull of end_cm,
        to see what drawing fewer of them saves. Returns an undo."""
        changed, meshes, ends = [], {}, {}
        for a in unreal.GameplayStatics.get_all_actors_of_class(self.world, unreal.Actor):
            for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
                s0, s1 = c.get_editor_property("instance_start_cull_distance"), c.get_editor_property("instance_end_cull_distance")
                ends[s1] = ends.get(s1, 0) + 1
                if (0 < s1 <= 5000) if ground else (s1 == 0):
                    c.set_cull_distances(int(end_cm * 0.8), int(end_cm))
                    changed.append((c, s0, s1))
                    m = c.get_editor_property("static_mesh")
                    if m and m.get_name() not in meshes:
                        try:
                            meshes[m.get_name()] = m.get_editor_property("nanite_settings").get_editor_property("enabled")
                        except Exception:
                            meshes[m.get_name()] = "?"
        log(f"@{'groundcull' if ground else 'cull'} {end_cm}: {len(changed)} components, nanite {meshes}, end culls {ends}")

        def undo():
            for c, s0, s1 in changed:
                c.set_cull_distances(s0, s1)
        return undo

    def screenshot(self, name):
        path = os.path.join(SHOTS, name + ".png")
        if os.path.exists(path):
            os.remove(path)
        self.cmd(f'HighResShot 1920x1080 filename="{path}"')
        yield (lambda: os.path.exists(path), 60)

    def script(self):
        ues.set_level_viewport_camera_info(v(RUN_FROM[0], RUN_FROM[1], RUN_FROM[2] + 300), unreal.Rotator(roll=0, pitch=80, yaw=0))
        yield 1
        les.editor_request_begin_play()
        yield (lambda: self.world is not None and self.hunter() is not None, 120)
        yield 2
        self.cmd("hunt.HideHUD 1")
        self.cmd("r.VSync 0")
        self.cmd("t.MaxFPS 0")
        # Per-pass GPU timings in the CSV (Metal has no ProfileGPU breakdown in this editor)
        self.cmd("r.GPUStatsEnabled 1")
        self.cmd("r.GPUCsvStatsEnabled 1")

        for name, xyz, yaw in SPOTS:
            yield from self.teleport(xyz, yaw)
            hunter = self.hunter()
            hunter.test_set_view(unreal.Rotator(roll=0, pitch=-4, yaw=yaw))
            yield STREAM_WAIT_S
            spot = {}
            spot["base"] = yield from self.measure(f"{name} base")
            yield from self.screenshot(name)
            for variant in VARIANTS:
                vname, cvars = variant[0], variant[1]
                revert = variant[2] if len(variant) > 2 else {}
                for k, val in cvars.items():
                    if k.startswith("@"):
                        continue
                    if k not in revert:
                        o = unreal.SystemLibrary.get_console_variable_float_value(k)
                        revert[k] = int(o) if float(o).is_integer() else o
                    self.cmd(f"{k} {val}")
                undos = []
                if "@cull" in cvars:
                    undos.append(self.set_ism_cull(cvars["@cull"]))
                if "@groundcull" in cvars:
                    undos.append(self.set_ism_cull(cvars["@groundcull"], ground=True))
                yield SETTLE_S
                spot[vname] = yield from self.measure(f"{name} {vname}")
                for k, o in revert.items():
                    self.cmd(f"{k} {o}")
                for u in undos:
                    u()
                yield SETTLE_S
            if VARIANTS:  # the baseline again, to see how much it drifted during the variants
                spot["base_end"] = yield from self.measure(f"{name} base_end")
            self.report["spots"][name] = spot

        if not ONLY:
            # Moving run: 25 s running from the meadow toward the forest edge.
            yield from self.teleport(RUN_FROM, RUN_YAW)
            hunter = self.hunter()
            hunter.test_set_view(unreal.Rotator(roll=0, pitch=-4, yaw=RUN_YAW))
            yield STREAM_WAIT_S
            d = unreal.Rotator(roll=0, pitch=0, yaw=RUN_YAW).get_forward_vector()
            start = hunter.get_actor_location()
            sub = unreal.HuntWorldSubsystem.get_hunt_subsystem(self.world)
            t0 = time.perf_counter()

            def run():
                # Run at 5.5 m/s of wall-clock time along the ground (a slow frame covers more
                # ground, like a real player would), so streaming and ground cover keep up or not.
                p = start + d * (550.0 * (time.perf_counter() - t0))
                g, ok = sub.find_ground(p)
                if ok:
                    hunter.set_actor_location(g + v(0, 0, 92), False, True)
            self.running = run
            before = set(glob.glob(os.path.join(CSV_DIR, "*.csv")))
            self.cmd("csvprofile start")
            self.frames = []
            yield RUN_S
            ft = sorted(self.frames)
            self.frames = None
            self.running = None
            self.cmd("csvprofile stop")
            yield (lambda: set(glob.glob(os.path.join(CSV_DIR, "*.csv"))) - before, 30)
            new = sorted(set(glob.glob(os.path.join(CSV_DIR, "*.csv"))) - before)
            yield 3
            dist = (hunter.get_actor_location() - start).length() / 100
            res = {"wall_ms": round(1000 * sum(ft) / len(ft), 1), "wall_p95_ms": round(1000 * ft[int(len(ft) * 0.95)], 1),
                   "wall_max_ms": round(1000 * ft[-1], 1), "frames": len(ft), "distance_m": round(dist, 1)}
            res.update(csv_summary(new[-1]) if new else {})
            self.report["run"] = res
            log(f"run: {json.dumps(res)}")


def csv_summary(path):
    """Mean of the main per-frame timing columns of an Unreal CSV profile."""
    import csv
    want = ["FrameTime", "GameThreadTime", "RenderThreadTime", "RHIThreadTime", "GPUTime",
            "RenderThreadTime_CriticalPath", "GameThreadTime_CriticalPath"]
    try:
        with open(path, newline="") as f:
            rows = list(csv.reader(f))
        head = rows[0]
        data = []
        for r in rows[1:]:
            if not r or r[0].startswith("["):   # metadata rows at the end
                break
            data.append(r)
        out = {}
        for col in want:
            if col in head:
                i = head.index(col)
                vals = []
                for r in data:
                    try:
                        vals.append(float(r[i]))
                    except (IndexError, ValueError):
                        pass
                if vals:
                    vals.sort()
                    out["csv_" + col] = round(sum(vals) / len(vals), 1)
                    out["csv_" + col + "_p50"] = round(vals[len(vals) // 2], 1)
        return out
    except Exception as e:  # keep the benchmark going
        return {"csv_error": str(e)}


Perf()
