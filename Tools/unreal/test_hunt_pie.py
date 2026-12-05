"""
Unreal Editor Python: scripted Play-In-Editor check of the step 3 hunting core.

  UnrealEditor ForestHunt.uproject /Game/Maps/L_Forest -ExecCmds="py Tools/unreal/test_hunt_pie.py"

What it does (all in PIE, with normal World Partition streaming):
  1. Drops the hunter on the meadow, finds a clear 320 m firing lane across the meadow.
  2. Screenshots: third person with a herd, a deer close up, aiming through the scope and over
     iron sights (Saved/Screenshots/HuntTest/).
  3. Ballistics: a broadside deer at 100 m, aimed at the heart, must take a heart hit with the
     bullet on the line of sight (zeroed at 100 m). At 300 m, aimed dead on the heart, the bullet
     must land about 37 cm low as predicted (and miss under the chest); aimed with that holdover,
     it must hit the heart. A vital hit must kill (death run, then down).
  4. Hearing: a deer 400 m behind the hunter, out of sight, must flee at the shot.
  5. Frame time (120 frames, third person, herds on) at the forest, meadow and river spots.

Results: Saved/HuntTest/report.json and FH: lines in the log. FH_QUIT=1 quits the editor after.
"""
import json
import math
import os
import time

import unreal

PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
SHOTS = os.path.join(PROJ, "Saved", "Screenshots", "HuntTest")
REPORT = os.path.join(PROJ, "Saved", "HuntTest", "report.json")
QUIT = os.environ.get("FH_QUIT", "0") == "1"
SKIP_PERF = os.environ.get("FH_SKIP_PERF", "0") == "1"  # skip the frame-time spots (slow)
STREAM_WAIT_S = float(os.environ.get("FH_STREAM_WAIT", "60"))
FRAMES = 120

# Ground heights (cm) from Terrain/Heightmap.png, so the hunter is placed near the ground and
# World Partition streams the right cells right away.
START = (129500.0, 135500.0, 8286.0)
PERF_SPOTS = [  # same spots as the step 2 frame-time table (capture_views.py)
    ("forest", (72400.0, 32000.0, 13796.0), 35.0),
    ("meadow", (130800.0, 133800.0, 8246.0), 200.0),
    ("river", (-69135.0, 59011.0, 7070.0), 82.0),
]

les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)


def log(msg):
    unreal.log("FH: " + msg)


def v(x, y, z=0.0):
    return unreal.Vector(x, y, z)


class HuntTest:
    def __init__(self):
        os.makedirs(SHOTS, exist_ok=True)
        os.makedirs(os.path.dirname(REPORT), exist_ok=True)
        unreal.ForestLandscapeLibrary.set_throttle_when_not_foreground(False)
        self.report = {"ballistics": [], "hearing": {}, "frame_ms": {}, "screenshots": []}
        self.gen = self.script()
        self.wait_until = time.time() + 5
        self.wait_cond = None
        self.frame_times = None
        self.last_wall = None
        self.finished = False
        self.handle = unreal.register_slate_post_tick_callback(self.tick)

    # --- plumbing -------------------------------------------------------------------------
    def tick(self, dt):
        # Wall-clock frame time (the tick's dt is clamped by the engine on slow frames).
        now_wall = time.perf_counter()
        if self.frame_times is not None and self.last_wall is not None:
            self.frame_times.append(now_wall - self.last_wall)
        self.last_wall = now_wall
        if self.finished:
            return
        try:
            now = time.time()
            if now < self.wait_until:
                return
            if self.wait_cond is not None:
                ok, deadline = self.wait_cond
                if not ok() and now < deadline:
                    return
                self.wait_cond = None
            step = next(self.gen)
            if isinstance(step, (int, float)):
                self.wait_until = now + step
            elif isinstance(step, tuple):  # (condition, timeout)
                self.wait_cond = (step[0], now + step[1])
        except StopIteration:
            self.finish()
        except Exception:
            import traceback
            unreal.log_error("FH: hunt test failed\n" + traceback.format_exc())
            self.report["error"] = traceback.format_exc()
            self.finish()

    def finish(self):
        if self.finished:
            return
        self.finished = True
        with open(REPORT, "w") as f:
            json.dump(self.report, f, indent=2)
        log("report -> " + REPORT)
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

    def cmd(self, c):
        # Through the player's controller, so viewport commands (HighResShot, shot) hit the game
        # viewport and not the editor's level viewport.
        pc = unreal.GameplayStatics.get_player_controller(self.world, 0)
        unreal.SystemLibrary.execute_console_command(self.world, c, pc)

    def sub(self):
        return unreal.HuntWorldSubsystem.get_hunt_subsystem(self.world)

    def hunter(self):
        return unreal.GameplayStatics.get_player_pawn(self.world, 0)

    def ground(self, x, y):
        g, found = self.sub().find_ground(v(x, y, 0))
        return g if found else None

    def clear(self, a, b, ignore):
        hit = unreal.SystemLibrary.line_trace_single(
            self.world, a, b, unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, ignore,
            unreal.DrawDebugTrace.NONE, True)
        return hit is None or not hit.to_tuple()[0]

    def screenshot(self, name, ui=False):
        path = os.path.join(SHOTS, name + ".png")
        if os.path.exists(path):
            os.remove(path)
        if ui:
            # Game view with the HUD (HighResShot leaves the HUD out).
            self.hunter().test_screenshot(path)
            yield (lambda: os.path.exists(path), 60)
        else:
            self.cmd(f'HighResShot 1920x1080 filename="{path}"')
            yield (lambda: os.path.exists(path), 60)
        self.report["screenshots"].append(path)
        log("screenshot " + path)

    def teleport(self, xyz, yaw):
        h = self.hunter()
        h.test_teleport(unreal.Vector2D(xyz[0], xyz[1]), yaw, xyz[2])
        yield 1
        yield (lambda: not h.is_waiting_for_ground(), 300)
        log(f"hunter at {h.get_actor_location()}")

    # --- the test ---------------------------------------------------------------------------
    def script(self):
        # PIE opens its own window; park the editor's level viewport looking at the sky so it
        # doesn't keep rendering the whole map behind it (that alone made PIE frames ~10x slower).
        ues.set_level_viewport_camera_info(v(START[0], START[1], START[2] + 300), unreal.Rotator(roll=0, pitch=80, yaw=0))
        yield 1
        les.editor_request_begin_play()
        yield (lambda: self.world is not None and self.hunter() is not None, 120)
        yield 2
        hunter = self.hunter()
        sub = self.sub()
        spawner = unreal.GameplayStatics.get_actor_of_class(self.world, unreal.HuntHerdSpawner)
        if spawner:
            spawner.set_editor_property("bAutoSpawn", False)
        unreal.HuntHerdSpawner.remove_all_deer(self.world)
        self.cmd("hunt.DeerSenses 2")   # hearing only while staging the shots
        self.cmd("hunt.DeerStay 1")     # calm deer stand still (PIE runs at ~1 fps here, so a walking deer moves a lot per frame)
        self.cmd("hunt.Debug 1")

        yield from self.teleport(START, 200)
        log(f"streaming wait {STREAM_WAIT_S:.0f} s")
        yield STREAM_WAIT_S
        start = hunter.get_actor_location()
        log(f"masks loaded: {sub.has_masks()}, meadow here {sub.sample_meadow(start):.2f}")

        # Firing lane: the yaw with the most meadow and a clear line of sight out to 320 m.
        eye = start + v(0, 0, 70)
        best = None
        for yaw in range(0, 360, 10):
            d = v(math.cos(math.radians(yaw)), math.sin(math.radians(yaw)))
            meadow = sum(sub.sample_meadow(start + d * (r * 1000.0)) for r in range(2, 33)) / 31
            ok = True
            for r in (100, 300):
                g = self.ground(start.x + d.x * r * 100, start.y + d.y * r * 100)
                if g is None or not self.clear(eye, g + v(0, 0, 75), [hunter]):
                    ok = False
                    break
            if ok and (best is None or meadow > best[1]):
                best = (yaw, meadow)
        if best is None:
            raise RuntimeError("no clear 300 m lane from the start spot")
        yaw = best[0]
        fwd = v(math.cos(math.radians(yaw)), math.sin(math.radians(yaw)))
        right = v(-fwd.y, fwd.x)
        log(f"firing lane yaw {yaw}, meadow {best[1]:.2f}")
        self.report["lane_yaw"] = yaw
        hunter.test_set_view(unreal.Rotator(roll=0, pitch=-2, yaw=yaw))
        unreal.HuntWorldSubsystem.get_hunt_subsystem(self.world).set_wind(yaw + 180, 3, True)

        def place(dist, side=0.0, herd=1, facing=None):
            p = start + fwd * dist + right * side
            deer = unreal.HuntHerdSpawner.spawn_deer(self.world, p, facing if facing is not None else yaw + 90, herd)
            if deer is None:
                raise RuntimeError(f"no ground for a deer at {dist / 100:.0f} m")
            return deer

        # --- Screenshots ---
        herd = [place(4000 + i * 250, -600 + i * 450, herd=9, facing=yaw + 70 + i * 25) for i in range(4)]
        yield 3
        yield from self.screenshot("01_third_person")
        hunter.test_set_view(unreal.Rotator(roll=0, pitch=-6, yaw=yaw))
        place(700, 150, herd=8, facing=yaw + 120)
        yield 2
        yield from self.screenshot("02_deer_close")
        unreal.HuntHerdSpawner.remove_all_deer(self.world)

        # A grazing herd close up, then the herd bolting from a shot's sound. Looking back along
        # the lane, so the sun is behind the camera.
        back = yaw + 180
        hunter.test_set_view(unreal.Rotator(roll=0, pitch=-7, yaw=back))
        herd2 = [place(-(1300 + i * 220), 500 - i * 260, herd=7, facing=back + 60 + i * 35) for i in range(5)]
        yield 4  # heads go down (the graze crossfade takes a second)
        yield from self.screenshot("07_grazing_herd")
        # The sound comes from the camera's right, so the herd runs off to the left, side on.
        centre = start - fwd * 1700
        sub.report_noise(centre + right * 6000, 150000, hunter, True)
        yield (lambda: max(d.get_velocity().length() for d in herd2) > 700, 30)
        yield 0.3
        yield from self.screenshot("08_deer_running")
        unreal.HuntHerdSpawner.remove_all_deer(self.world)

        # --- Ballistics ---
        hunter.set_editor_property("bTestNoSway", True)
        rifle = hunter.get_rifle()

        def shoot(name, dist, hold_cm, expect_zone):
            # The previous shot's sound is still spreading (343 m/s, out to 1.5 km): let it pass
            # before a fresh deer is placed, or the new deer hears it and runs. Game time runs
            # slower than wall time in a slow PIE, so ask the subsystem rather than counting seconds.
            yield (lambda: not sub.has_pending_noises(), 60)
            deer = place(dist)
            hunter.test_set_aiming(True, True, 2)
            # Let the deer settle on the slope (a fresh spawn slides a little), then aim where it is now.
            yield 3
            yield (lambda: deer.get_velocity().length() < 5, 10)
            if name == "100m":
                eye0 = hunter.get_actor_location() + v(0, 0, 70)
                hunter.test_set_view(unreal.MathLibrary.find_look_at_rotation(eye0, deer.get_heart_location()))
                yield 1
                yield from self.screenshot("03_aim_scope", ui=True)
            heart = deer.get_heart_location()
            if hold_cm is None:  # hold over by the predicted drop at this deer's actual range
                hold_cm = round(-rifle.predict_offset_at_range((heart - (hunter.get_actor_location() + v(0, 0, 70))).length(), True), 1)
            aim = heart + v(0, 0, hold_cm)
            shot = hunter.test_fire_at(aim)
            yield (lambda: sub.get_shot_report(shot).resolved, 5)
            yield 0.2
            rep = sub.get_shot_report(shot)
            eye, imp = rep.eye, rep.impact_point
            los = (aim - eye)
            los_len = los.length()
            los_dir = los * (1.0 / los_len)
            along = (imp - eye).dot(los_dir)
            on_line = eye + los_dir * along
            offset = imp.z - on_line.z
            predicted = rifle.predict_offset_at_range(along, True)
            yield (lambda: deer.is_dead() or deer.get_deer_state_name() not in ("Graze", "Wander", "Alert"), 3)
            yield (lambda: deer.is_dead(), 14 if rep.zone in ("Heart", "Lungs") else 0.1)
            result = {
                "name": name, "range_m": round(along / 100, 1), "holdover_cm": hold_cm,
                "zone": rep.zone, "expected_zone": expect_zone,
                "offset_cm": round(offset, 1), "predicted_offset_cm": round(predicted, 1),
                "flight_s": round(rep.flight_time, 3), "deer_state": deer.get_deer_state_name(),
                "deer_dead": deer.is_dead(),
            }
            result["pass"] = (abs(offset - predicted) < 3.0 and
                              (rep.zone == expect_zone or (expect_zone == "Miss" and rep.zone in ("Terrain", "Body", "None"))) and
                              (deer.is_dead() if expect_zone in ("Heart", "Lungs") else True))
            self.report["ballistics"].append(result)
            log(f"shot {name}: {json.dumps(result)}")
            hunter.test_set_aiming(False, True, 0)

        yield from shoot("100m", 10000, 0.0, "Heart")
        # The downed deer through the scope at 6x.
        down = [d for d in unreal.GameplayStatics.get_all_actors_of_class(self.world, unreal.HuntDeer) if d.is_dead()]
        if down:
            eye0 = hunter.get_actor_location() + v(0, 0, 70)
            hunter.test_set_view(unreal.MathLibrary.find_look_at_rotation(eye0, down[0].get_actor_location()))
            hunter.test_set_aiming(True, True, 1)
            yield 2
            yield from self.screenshot("04_deer_down")  # no HUD: the scope view at 6x
            hunter.test_set_aiming(False, True, 0)
        unreal.HuntHerdSpawner.remove_all_deer(self.world)
        yield from shoot("300m_dead_on", 30000, 0.0, "Miss")
        unreal.HuntHerdSpawner.remove_all_deer(self.world)
        yield 2
        yield from shoot("300m_holdover", 30000, None, "Heart")
        unreal.HuntHerdSpawner.remove_all_deer(self.world)

        # Iron sights screenshot.
        hunter.set_editor_property("bTestNoSway", False)
        hunter.test_set_view(unreal.Rotator(roll=0, pitch=-1, yaw=yaw))
        hunter.test_set_aiming(True, False, 0)
        place(5000, 0)
        yield 2
        yield from self.screenshot("05_aim_iron", ui=True)
        hunter.test_set_aiming(False, True, 0)
        unreal.HuntHerdSpawner.remove_all_deer(self.world)

        # --- Hearing: a deer behind the hunter, out of sight, hears the shot and flees ---
        yield (lambda: not sub.has_pending_noises(), 60)  # let earlier shots' sound die out first
        listener = place(-40000, 0, herd=5)
        yield 2
        before = listener.get_deer_state_name()
        target = self.ground(start.x + fwd.x * 5000, start.y + fwd.y * 5000)
        shot = hunter.test_fire_at(target)
        yield 0.5
        early = listener.get_deer_state_name()  # sound needs 1.2 s to cover 400 m
        yield 1.5
        after = listener.get_deer_state_name()
        self.report["hearing"] = {"distance_m": 400, "before": before, "after_0_5s": early, "after_2s": after,
                                  "pass": before in ("Graze", "Wander") and after == "Flee"}
        log(f"hearing: {before} -> {early} (0.5 s) -> {after} (2 s)")
        unreal.HuntHerdSpawner.remove_all_deer(self.world)
        hunter.set_editor_property("bTestNoSway", False)

        # --- Frame time with herds on and all senses ---
        if SKIP_PERF:
            return
        self.cmd("hunt.DeerSenses 7")
        self.cmd("hunt.DeerStay 0")
        self.cmd("hunt.Debug 0")
        if spawner:
            spawner.set_editor_property("bAutoSpawn", True)
        for name, xy, view_yaw in PERF_SPOTS:
            yield from self.teleport(xy, view_yaw)
            hunter.test_set_view(unreal.Rotator(roll=0, pitch=-4, yaw=view_yaw))
            yield STREAM_WAIT_S
            self.frame_times = []
            yield (lambda: len(self.frame_times) >= FRAMES, 600)
            ft = self.frame_times[-FRAMES:]
            self.frame_times = None
            ms = 1000.0 * sum(ft) / len(ft)
            self.report["frame_ms"][name] = round(ms, 1)
            log(f"frame time {name}: {ms:.1f} ms")
            if name == "meadow":
                yield from self.screenshot("06_meadow_herds")


HuntTest()
