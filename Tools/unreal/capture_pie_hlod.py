"""
Unreal Editor Python: check distant trees with real game streaming (Play In Editor).

Starts PIE in L_Forest, moves the player to an aerial spot and a far-horizon spot, and takes
screenshots with HLODs on and off (wp.Runtime.HLOD). World Partition streams cells around the
player exactly as in a game (main grid loading range 768 m), so anything farther away only shows
if it has an HLOD. Screenshots: Saved/Screenshots/HLODCheck/. Run in the full editor:

  UnrealEditor ForestHunt.uproject /Game/Maps/L_Forest -ExecCmds="py Tools/unreal/capture_pie_hlod.py"

FH_QUIT=1 quits the editor afterwards.
"""
import os
import time

import unreal

PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
OUT_DIR = os.path.join(PROJ, "Saved", "Screenshots", "HLODCheck")
QUIT = os.environ.get("FH_QUIT", "0") == "1"
STREAM_WAIT_S = float(os.environ.get("FH_STREAM_WAIT", "45"))  # PIE runs slowly while cells stream in
ONLY = [v for v in os.environ.get("FH_SPOTS", "").split(",") if v]  # e.g. FH_SPOTS=horizon

# name, location (cm), rotation (pitch, yaw)
SPOTS = [
    ("aerial", unreal.Vector(0, -60000, 50000), (-28, 90)),
    ("horizon", unreal.Vector(130800, 133800, 9000), (-2, 200)),  # meadow, looking across the valley
]

if ONLY:
    SPOTS = [s for s in SPOTS if s[0] in ONLY]

les = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
ues = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)


def log(msg):
    unreal.log("FH: " + msg)


class PieCheck:
    def __init__(self):
        os.makedirs(OUT_DIR, exist_ok=True)
        unreal.ForestLandscapeLibrary.set_throttle_when_not_foreground(False)
        self.steps = [(name, loc, rot, hlod) for name, loc, rot in SPOTS for hlod in (1, 0)]
        self.i = -1
        self.t = time.time() + 5
        self.phase = "start"
        self.path = None
        self.handle = unreal.register_slate_post_tick_callback(self.tick)

    def tick(self, dt):
        try:
            self._tick()
        except Exception:
            import traceback
            unreal.log_error("FH: PIE check failed\n" + traceback.format_exc())
            self.done()

    def _tick(self):
        now = time.time()
        if now < self.t:
            return
        if self.phase == "ending":  # quit only after PIE has shut down
            return self.done()
        if self.phase == "start":
            les.editor_request_begin_play()
            self.phase, self.t = "wait_pie", now + 2
            return
        gw = ues.get_game_world()
        if self.phase == "wait_pie":
            if gw and unreal.GameplayStatics.get_player_pawn(gw, 0):
                self.phase = "next"
            else:
                self.t = now + 1
            return
        if self.phase == "shot":
            if not os.path.exists(self.path) and now - self.shot_t < 60:
                return
            self.phase = "next"
        if self.phase == "next":
            self.i += 1
            if self.i >= len(self.steps):
                return self.done()
            name, loc, (pitch, yaw), hlod = self.steps[self.i]
            pawn = unreal.GameplayStatics.get_player_pawn(gw, 0)
            pawn.set_actor_location(loc, False, True)
            pc = unreal.GameplayStatics.get_player_controller(gw, 0)
            pc.set_control_rotation(unreal.Rotator(roll=0, pitch=pitch, yaw=yaw))
            unreal.SystemLibrary.execute_console_command(gw, f"wp.Runtime.HLOD {hlod}")
            # Let World Partition stream the cells around the new spot (first visit) and settle.
            self.t = now + (STREAM_WAIT_S if hlod == 1 else 8)
            self.phase = "capture"
            return
        if self.phase == "capture":
            name, loc, rot, hlod = self.steps[self.i]
            self.path = os.path.join(OUT_DIR, f"{name}_hlod{'on' if hlod else 'off'}.png")
            if os.path.exists(self.path):
                os.remove(self.path)
            unreal.SystemLibrary.execute_console_command(gw, f'HighResShot 1920x1080 filename="{self.path}"')
            log(f"{name}, HLOD {'on' if hlod else 'off'} -> {self.path}")
            self.shot_t = now
            self.phase = "shot"

    def done(self):
        if self.phase != "ending":
            les.editor_request_end_play()
            log("PIE check done")
            self.phase, self.t = "ending", time.time() + 3
            return
        unreal.unregister_slate_post_tick_callback(self.handle)
        if QUIT:
            unreal.SystemLibrary.quit_editor()


PieCheck()
