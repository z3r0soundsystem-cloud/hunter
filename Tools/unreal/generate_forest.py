"""
Unreal Editor Python: generate the forest PCG volume(s), wait for completion,
report instance counts per mesh and save. Runs on editor ticks, so use it in the
full editor (GUI or `UnrealEditor <project> -ExecutePythonScript=...`).

Set FH_PCG_VOLUMES (comma separated actor labels) to choose volumes; default is
PCG_ForestTrees_Volume. FH_SAVE=0 skips saving, FH_QUIT=1 quits the editor when done.
Results are also written to Saved/ForestGeneration.json.
"""
import json
import os
import time

import unreal

PROJ = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
VOLUMES = [v for v in os.environ.get("FH_PCG_VOLUMES", "PCG_ForestTrees_Volume").split(",") if v]
SAVE = os.environ.get("FH_SAVE", "1") != "0"
QUIT = os.environ.get("FH_QUIT", "0") == "1"
TIMEOUT_S = 3600

eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def log(msg):
    unreal.log("FH: " + msg)


def count_instances():
    counts = {}
    for a in eas.get_all_level_actors():
        if a.get_class().get_name() != "PCGPartitionActor":
            continue
        for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            m = c.get_editor_property("static_mesh")
            name = m.get_name() if m else "None"
            counts[name] = counts.get(name, 0) + c.get_instance_count()
    return counts


class Runner:
    def __init__(self):
        self.components = []
        for label in VOLUMES:
            actor = next((a for a in eas.get_all_level_actors() if a.get_actor_label() == label), None)
            if not actor:
                unreal.log_error(f"FH: volume {label} not found")
                continue
            self.components.append((label, actor.get_component_by_class(unreal.PCGComponent)))
        self.start = time.time()
        self.idle_ticks = 0
        self.started = False
        self.handle = unreal.register_slate_post_tick_callback(self.tick)

    def tick(self, dt):
        if not self.started:
            for label, c in self.components:
                c.cleanup_local(True)
                c.generate_local(True)
                log(f"{label}: generation started")
            self.started = True
            return
        generating, local = 0, 0
        for _, c in self.components:
            g, n = unreal.ForestLandscapeLibrary.get_pcg_components_generating(c)
            generating += g
            local += n
        elapsed = time.time() - self.start
        if int(elapsed) % 30 == 0 and int(elapsed) != getattr(self, "_last", -1):
            self._last = int(elapsed)
            log(f"{elapsed:.0f}s: {generating} generating, {local} partition components")
        self.idle_ticks = self.idle_ticks + 1 if generating == 0 else 0
        if self.idle_ticks >= 30 or elapsed > TIMEOUT_S:
            unreal.unregister_slate_post_tick_callback(self.handle)
            self.finish(elapsed, local, timed_out=elapsed > TIMEOUT_S)

    def finish(self, elapsed, local, timed_out):
        counts = count_instances()
        total = sum(counts.values())
        log(f"generation {'TIMED OUT' if timed_out else 'done'} in {elapsed:.0f}s, {local} partition components, {total} instances")
        for name, n in sorted(counts.items(), key=lambda kv: -kv[1]):
            log(f"  {name}: {n}")
        out = os.path.join(PROJ, "Saved", "ForestGeneration.json")
        json.dump({"seconds": round(elapsed), "partition_components": local, "instances": counts, "timed_out": timed_out},
                  open(out, "w"), indent=1)
        if SAVE:
            log(f"saved: {unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)}")
        if QUIT:
            unreal.SystemLibrary.quit_editor()


Runner()
