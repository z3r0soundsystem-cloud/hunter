"""
Blender (headless): re-rig the Tripo red deer and bake its animations for Unreal.

  Blender -b --factory-startup --python Tools/blender/rerig_tripo_deer.py -- <tripo.fbx> <out dir>

Why: the Tripo export's quadruped rig is broken. The right hind leg is a single bone that sticks
out sideways through the flank (and carries the whole leg's skin), the skeleton is 1 m tall at
1/100 scale, and the file has no animations. So this script:

  1. keeps only the mesh, bakes its transforms, centres it between the legs and scales it to
     red deer size (shoulder ~1.15 m, nose to tail ~1.7 m), facing -Y;
  2. builds a clean 27-bone quadruped skeleton fitted to the mesh (joint positions measured
     from cross-sections of the legs and body);
  3. skins it with Blender's automatic (bone heat) weights, with a nearest-bone fallback;
  4. bakes in-place loops (idle, graze, walk, gallop) and a death clip: legs by IK on a gait
     cycle, spine, neck and head by forward kinematics;
  5. writes SK_RedDeer.fbx (mesh + skeleton) and one A_RedDeer_<clip>.fbx per clip.
"""
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector

ARGS = sys.argv[sys.argv.index("--") + 1:]
SRC, OUT = ARGS[0], ARGS[1]
RENDER = len(ARGS) > 2 and ARGS[2] == "--render"
os.makedirs(OUT, exist_ok=True)

FPS = 30
SCALE = 1.8                      # Tripo mesh is ~1 m tall with antlers; a red deer stag is ~1.8x that
CENTRE = Vector((0.042, 0.12, 0.0))  # between the four legs, on the ground (original mesh metres)


def T(x, y, z):
    """Original mesh metres -> rig space (centred, scaled)."""
    return (Vector((x, y, z)) - CENTRE) * SCALE


# --- 1. mesh only ------------------------------------------------------------------------
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.render.fps = FPS
bpy.ops.import_scene.fbx(filepath=SRC)
bpy.context.scene.render.fps = FPS          # the import resets it to the file's 24 fps
bpy.context.scene.render.fps_base = 1.0
mesh = next(o for o in bpy.data.objects if o.type == "MESH")
for o in [o for o in bpy.data.objects if o.type == "ARMATURE"]:
    mw = mesh.matrix_world.copy()
    mesh.parent = None
    mesh.matrix_world = mw
    bpy.data.objects.remove(o)
for m in list(mesh.modifiers):
    mesh.modifiers.remove(m)
mesh.vertex_groups.clear()
mesh.data.transform(mesh.matrix_world)
mesh.matrix_world = Matrix.Identity(4)
mesh.data.transform(Matrix.Scale(SCALE, 4) @ Matrix.Translation(-CENTRE))
mesh.name = mesh.data.name = "SK_RedDeer"
zmin = min(v.co.z for v in mesh.data.vertices)
mesh.data.transform(Matrix.Translation((0, 0, -zmin)))
print(f"DEER mesh {len(mesh.data.vertices)} verts, dims {tuple(round(d, 3) for d in mesh.dimensions)}")

# --- 2. skeleton -------------------------------------------------------------------------
# (name, head, tail, parent, connected). Forward is -Y, left is +X.
BONES = [
    ("root", Vector((0, 0, 0)), Vector((0, -0.25, 0)), None, False),
    ("pelvis", T(.042, .36, .60), T(.042, .20, .62), "root", False),
    ("spine_01", T(.042, .20, .62), T(.042, .04, .62), "pelvis", True),
    ("spine_02", T(.042, .04, .62), T(.042, -.10, .61), "spine_01", True),
    ("neck_01", T(.042, -.10, .61), T(.035, -.22, .67), "spine_02", True),
    ("neck_02", T(.035, -.22, .67), T(.025, -.31, .76), "neck_01", True),
    ("head", T(.025, -.31, .76), T(-.02, -.50, .71), "neck_02", True),
    ("tail", T(.042, .40, .60), T(.042, .47, .55), "pelvis", False),
    # front legs
    ("scapula_l", T(.07, -.08, .62), T(.095, -.13, .50), "spine_02", False),
    ("upperarm_l", T(.095, -.13, .50), T(.105, -.085, .38), "scapula_l", True),
    ("forearm_l", T(.105, -.085, .38), T(.110, -.077, .25), "upperarm_l", True),
    ("cannon_fl", T(.110, -.077, .25), T(.115, -.071, .08), "forearm_l", True),
    ("hoof_fl", T(.115, -.071, .08), T(.118, -.10, .0), "cannon_fl", True),
    ("scapula_r", T(.015, -.08, .62), T(-.005, -.15, .50), "spine_02", False),
    ("upperarm_r", T(-.005, -.15, .50), T(-.01, -.11, .38), "scapula_r", True),
    ("forearm_r", T(-.01, -.11, .38), T(-.019, -.13, .25), "upperarm_r", True),
    ("cannon_fr", T(-.019, -.13, .25), T(-.024, -.145, .08), "forearm_r", True),
    ("hoof_fr", T(-.024, -.145, .08), T(-.03, -.17, .0), "cannon_fr", True),
    # hind legs
    ("thigh_l", T(.075, .32, .58), T(.10, .26, .42), "pelvis", False),
    ("shin_l", T(.10, .26, .42), T(.082, .36, .27), "thigh_l", True),
    ("cannon_hl", T(.082, .36, .27), T(.103, .31, .07), "shin_l", True),
    ("hoof_hl", T(.103, .31, .07), T(.114, .27, .0), "cannon_hl", True),
    ("thigh_r", T(.01, .33, .58), T(-.01, .30, .42), "pelvis", False),
    ("shin_r", T(-.01, .30, .42), T(.012, .40, .27), "thigh_r", True),
    ("cannon_hr", T(.012, .40, .27), T(0.0, .405, .07), "shin_r", True),
    ("hoof_hr", T(0.0, .405, .07), T(-.014, .385, .0), "cannon_hr", True),
]
for i, b in enumerate(BONES):  # the ground moved with zmin; keep the skeleton on the same ground
    BONES[i] = (b[0], b[1] - Vector((0, 0, zmin)) if b[0] != "root" else b[1],
                b[2] - Vector((0, 0, zmin)) if b[0] != "root" else b[2], b[3], b[4])

arm_data = bpy.data.armatures.new("Armature")
arm = bpy.data.objects.new("Armature", arm_data)   # UE drops an armature object named "Armature"
bpy.context.scene.collection.objects.link(arm)
bpy.context.view_layer.objects.active = arm
bpy.ops.object.mode_set(mode="EDIT")
for name, h, t, parent, conn in BONES:
    eb = arm_data.edit_bones.new(name)
    eb.head, eb.tail = h, t
    if parent:
        eb.parent = arm_data.edit_bones[parent]
        eb.use_connect = conn
bpy.ops.armature.select_all(action="SELECT")
bpy.ops.armature.calculate_roll(type="GLOBAL_POS_X")
bpy.ops.object.mode_set(mode="OBJECT")
arm_data.bones["root"].use_deform = False

# --- 3. skin -----------------------------------------------------------------------------
bpy.ops.object.select_all(action="DESELECT")
mesh.select_set(True)
arm.select_set(True)
bpy.context.view_layer.objects.active = arm
bpy.ops.object.parent_set(type="ARMATURE_AUTO")


def seg_dist(p, a, b):
    ab = b - a
    t = max(0.0, min(1.0, (p - a).dot(ab) / ab.length_squared))
    return (a + ab * t - p).length


deform = [b for b in arm_data.bones if b.use_deform]
groups = {g.name: g for g in mesh.vertex_groups}
fixed = 0
for v in mesh.data.vertices:
    if not any(g.weight > 1e-4 for g in v.groups):
        best = min(deform, key=lambda b: seg_dist(v.co, b.head_local, b.tail_local))
        g = groups.get(best.name) or mesh.vertex_groups.new(name=best.name)
        groups[best.name] = g
        g.add([v.index], 1.0, "REPLACE")
        fixed += 1
print(f"DEER skin: bone heat done, {fixed} vertices with no weight given to the nearest bone")
# Keep at most 4 influences per vertex (what most engines and LODs expect) and normalise.
bpy.context.view_layer.objects.active = mesh
bpy.ops.object.mode_set(mode="WEIGHT_PAINT")
bpy.ops.object.vertex_group_limit_total(group_select_mode="ALL", limit=4)
bpy.ops.object.vertex_group_normalize_all(group_select_mode="ALL", lock_active=False)
bpy.ops.object.mode_set(mode="OBJECT")

# --- 4. animation ------------------------------------------------------------------------
bpy.context.view_layer.objects.active = arm
bpy.ops.object.mode_set(mode="POSE")
pose = arm.pose.bones
LEGS = {  # IK bone (cannon), chain length, rest target (fetlock), gait key
    "fl": ("cannon_fl", 3), "fr": ("cannon_fr", 3), "hl": ("cannon_hl", 3), "hr": ("cannon_hr", 3),
}
targets = {}
for key, (bone, chain) in LEGS.items():
    e = bpy.data.objects.new(f"ik_{key}", None)
    bpy.context.scene.collection.objects.link(e)
    e.location = arm_data.bones[bone].tail_local.copy()
    c = pose[bone].constraints.new("IK")
    c.target = e
    c.chain_count = chain
    c.use_tail = True
    targets[key] = (e, arm_data.bones[bone].tail_local.copy())

FK = ["root", "pelvis", "spine_01", "spine_02", "neck_01", "neck_02", "head", "tail",
      "scapula_l", "scapula_r", "hoof_fl", "hoof_fr", "hoof_hl", "hoof_hr"]
X, Y, Z = Vector((1, 0, 0)), Vector((0, 1, 0)), Vector((0, 0, 1))


def update():
    bpy.context.view_layer.update()


def rot(bone, axis, deg):
    """Rotate a pose bone about a world axis through its head (armature space = world here)."""
    pb = pose[bone]
    m = pb.matrix.copy()
    p = m.translation.copy()
    pb.matrix = Matrix.Translation(p) @ Matrix.Rotation(math.radians(deg), 4, axis) @ Matrix.Translation(-p) @ m
    update()


def reset():
    for pb in pose:
        pb.location = (0, 0, 0)
        pb.rotation_mode = "QUATERNION"
        pb.rotation_quaternion = (1, 0, 0, 0)
        pb.scale = (1, 1, 1)
    update()


def smooth(u):
    return u * u * (3 - 2 * u)


def foot(phase, duty, stride, lift):
    """Foot offset (dy, dz) for a gait phase in [0,1). Stance: foot slides back on the ground."""
    phase %= 1.0
    if phase < duty:
        return -stride / 2 + stride * (phase / duty), 0.0
    u = (phase - duty) / (1 - duty)
    return stride / 2 - stride * smooth(u), lift * math.sin(math.pi * u)


def key_frame(f):
    for b in FK:
        pose[b].keyframe_insert("rotation_quaternion", frame=f)
    pose["root"].keyframe_insert("location", frame=f)
    for e, _ in targets.values():
        e.keyframe_insert("location", frame=f)


def walk_like(t, period, duty, stride, lift, phases, bob, pitch, neck):
    s = t / period
    reset()
    # body bob twice per cycle; pitch rocks once per cycle (gallop)
    pose["root"].location = (0, 0, 0)
    root_z = -bob * (0.5 + 0.5 * math.cos(4 * math.pi * s)) if pitch == 0 else -bob * (0.5 + 0.5 * math.cos(2 * math.pi * s))
    pb = pose["root"]
    m = pb.matrix.copy()
    pb.matrix = Matrix.Translation((0, 0, root_z)) @ m
    update()
    if pitch:
        rot("pelvis", X, pitch * math.sin(2 * math.pi * s))
        rot("spine_02", X, -pitch * 0.8 * math.sin(2 * math.pi * s + 0.6))
    rot("neck_01", X, neck[0] + neck[1] * math.sin(2 * math.pi * s * (2 if not pitch else 1)))
    rot("tail", X, -10 + 6 * math.sin(2 * math.pi * s))
    for key, (e, rest) in targets.items():
        dy, dz = foot(s + phases[key], duty, stride, lift)
        e.location = rest + Vector((0, dy, dz + root_z * 0.0))
    update()


def clip_idle(t):
    reset()
    s = t / 3.0
    rot("spine_02", X, 0.8 * math.sin(2 * math.pi * s * 3))          # breathing
    rot("neck_01", Z, 6 * math.sin(2 * math.pi * s))                  # looks around
    rot("neck_02", X, -4 + 2 * math.sin(2 * math.pi * s * 2))
    rot("head", Z, 8 * math.sin(2 * math.pi * s + 1.0))
    rot("tail", X, -10 + (12 * math.sin(2 * math.pi * s * 6) if 0.4 < s < 0.6 else 0))
    for e, rest in targets.values():
        e.location = rest
    update()


def clip_graze(t):
    reset()
    s = t / 3.0
    rot("spine_02", X, 6)
    rot("neck_01", X, 68)
    rot("neck_02", X, 30 + 3 * math.sin(2 * math.pi * s * 3))
    rot("head", X, 22 + 4 * math.sin(2 * math.pi * s * 6))            # cropping grass
    rot("head", Z, 6 * math.sin(2 * math.pi * s))
    rot("scapula_l", X, 4)
    rot("scapula_r", X, 4)
    rot("tail", X, -12 + 4 * math.sin(2 * math.pi * s * 2))
    for key, (e, rest) in targets.items():
        e.location = rest + (Vector((0, -0.10, 0)) if key in ("fl", "fr") else Vector((0, 0.04, 0)))
    update()


def clip_death(t):
    reset()
    a = smooth(min(1.0, t / 1.0))
    roll = 84 * a
    drop = 0.0
    # Roll the whole body onto its right side about the line under the feet; legs fold a little.
    pb = pose["root"]
    m = pb.matrix.copy()
    R = Matrix.Rotation(math.radians(-roll), 4, Y)
    pb.matrix = Matrix.Translation((0, 0, drop)) @ R @ m
    update()
    rot("neck_01", X, -30 * a)
    rot("head", X, -15 * a)
    rot("tail", X, 10 * a)
    for key, (e, rest) in targets.items():
        fold = Vector((0, (0.12 if key in ("fl", "fr") else -0.10) * a, 0.18 * a))
        e.location = R @ (rest + fold)
    update()


CLIPS = {
    # name: (frames, loop, function)
    "Idle": (90, True, clip_idle),
    "Graze": (90, True, clip_graze),
    # lateral-sequence walk: LH, LF, RH, RF a quarter cycle apart
    "Walk": (24, True, lambda t: walk_like(t, 24 / FPS, 0.64, 0.50, 0.12,
                                           {"hl": 0.0, "fl": 0.25, "hr": 0.5, "fr": 0.75}, 0.02, 0, (2, 2))),
    # rotary gallop: hinds together-ish, then fronts
    "Run": (15, True, lambda t: walk_like(t, 15 / FPS, 0.30, 1.30, 0.35,
                                          {"hl": 0.0, "hr": 0.08, "fl": 0.46, "fr": 0.56}, 0.07, 7, (-8, 6))),
    "Death": (36, False, clip_death),
}
# Ground speed each loop covers (m/s), for play-rate matching in Unreal.
for name, (frames, loop, fn) in CLIPS.items():
    if name == "Walk":
        print(f"DEER clip speed Walk {0.50 / (0.64 * frames / FPS):.2f} m/s")
    if name == "Run":
        print(f"DEER clip speed Run {1.30 / (0.30 * frames / FPS):.2f} m/s")

arm.animation_data_create()
for e, _ in targets.values():
    e.animation_data_create()
baked = {}
for name, (frames, loop, fn) in CLIPS.items():
    act = bpy.data.actions.new(f"{name}_src")
    arm.animation_data.action = act
    for e, _ in targets.values():
        e.animation_data.action = bpy.data.actions.new(f"{name}_{e.name}")
    last = frames if loop else frames - 1
    for f in range(0, last + 1):
        bpy.context.scene.frame_set(f)
        fn(f / FPS)
        key_frame(f)
    bpy.context.scene.frame_start, bpy.context.scene.frame_end = 0, last
    bpy.ops.pose.select_all(action="SELECT")
    bpy.ops.nla.bake(frame_start=0, frame_end=last, step=1, only_selected=False, visual_keying=True,
                     clear_constraints=False, clear_parents=False, use_current_action=False,
                     bake_types={"POSE"})
    out_act = arm.animation_data.action
    out_act.name = f"A_RedDeer_{name}"
    baked[name] = (out_act, last)
    print(f"DEER baked {name}: {last + 1} frames")

# Optional check renders: a few frames of each clip, side view, x-ray bones.
if RENDER:
    sc = bpy.context.scene
    sc.render.engine = "BLENDER_WORKBENCH"
    sc.display.shading.light = "STUDIO"
    sc.display.shading.color_type = "TEXTURE"
    sc.render.resolution_x, sc.render.resolution_y = 800, 560
    cam = bpy.data.cameras.new("cam")
    cam.type = "ORTHO"
    cam.ortho_scale = 3.0
    co = bpy.data.objects.new("cam", cam)
    sc.collection.objects.link(co)
    sc.camera = co
    co.location, co.rotation_euler = (5, 0, 0.9), (math.pi / 2, 0, math.pi / 2)
    for name, (act, last) in baked.items():
        arm.animation_data.action = act
        for i, f in enumerate(sorted({0, last // 4, last // 2, (3 * last) // 4, last})):
            sc.frame_set(f)
            sc.render.filepath = os.path.join(OUT, "check", f"{name}_{i}.png")
            bpy.ops.render.render(write_still=True)

# --- 5. export ---------------------------------------------------------------------------
bpy.ops.object.mode_set(mode="OBJECT")
for pb in pose:
    for c in list(pb.constraints):
        pb.constraints.remove(c)
for e, _ in targets.values():
    bpy.data.objects.remove(e)
common = dict(use_selection=True, apply_unit_scale=True, apply_scale_options="FBX_SCALE_NONE",
              add_leaf_bones=False, primary_bone_axis="Y", secondary_bone_axis="X",
              armature_nodetype="NULL", use_armature_deform_only=False, axis_forward="-Z", axis_up="Y")
arm.animation_data.action = None
reset()
bpy.ops.object.select_all(action="DESELECT")
mesh.select_set(True)
arm.select_set(True)
bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, "SK_RedDeer.fbx"), object_types={"ARMATURE", "MESH"},
                         bake_anim=False, mesh_smooth_type="FACE", path_mode="COPY", embed_textures=False, **common)
for name, (act, last) in baked.items():
    arm.animation_data.action = act
    bpy.context.scene.frame_start, bpy.context.scene.frame_end = 0, last
    bpy.ops.object.select_all(action="DESELECT")
    arm.select_set(True)
    bpy.ops.export_scene.fbx(filepath=os.path.join(OUT, f"A_RedDeer_{name}.fbx"), object_types={"ARMATURE"},
                             bake_anim=True, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False,
                             bake_anim_force_startend_keying=True, bake_anim_simplify_factor=0.0, **common)
print("DEER export done ->", OUT)
