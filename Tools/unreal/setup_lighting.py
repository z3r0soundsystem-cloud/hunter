"""
Unreal Editor Python: temperate-forest lighting for L_Forest. Safe to re-run.

  - Sun a bit lower and slightly warm, sky light recaptured in real time.
  - Exponential height fog with a second, denser layer near the valley floors.
  - One unbound post-process volume: softer contrast, a little more saturation, and
    an exposure range so bright meadows don't blow out.

Run with /Game/Maps/L_Forest open:  Tools > Execute Python Script > Tools/unreal/setup_lighting.py
"""
import unreal

eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)

SUN_PITCH, SUN_YAW = -38.0, 135.0
SUN_LUX = 8.0
SUN_COLOR = unreal.Color(r=255, g=242, b=224, a=255)  # slightly warm
VALLEY_Z = 4000.0   # cm, roughly the lower valleys of the terrain

FOG_LABEL = "FH_HeightFog"
PPV_LABEL = "FH_PostProcess"


def log(msg):
    unreal.log("FH: " + msg)


def find(cls, label=None):
    for a in eas.get_all_level_actors():
        if isinstance(a, cls) and (label is None or a.get_actor_label() == label):
            return a
    return None


def spawn(cls, label, loc=unreal.Vector(0, 0, 0)):
    a = find(cls, label) or find(cls)
    if not a:
        a = eas.spawn_actor_from_class(cls, loc)
    a.set_actor_label(label)
    return a


def main():
    sun = find(unreal.DirectionalLight)
    if sun:
        sun.set_actor_rotation(unreal.Rotator(roll=0, pitch=SUN_PITCH, yaw=SUN_YAW), False)
        c = sun.get_component_by_class(unreal.DirectionalLightComponent)
        c.set_editor_property("intensity", SUN_LUX)
        c.set_editor_property("light_color", SUN_COLOR)
        c.set_editor_property("atmosphere_sun_light", True)
        log(f"sun pitch {SUN_PITCH}, {SUN_LUX} lux")

    sky = find(unreal.SkyLight)
    if sky:
        c = sky.get_component_by_class(unreal.SkyLightComponent)
        c.set_editor_property("real_time_capture", True)
        c.set_editor_property("intensity", 1.1)
        log("sky light: real-time capture")

    fog = spawn(unreal.ExponentialHeightFog, FOG_LABEL, unreal.Vector(0, 0, VALLEY_Z))
    fog.set_actor_location(unreal.Vector(0, 0, VALLEY_Z), False, False)
    fc = fog.get_component_by_class(unreal.ExponentialHeightFogComponent)
    fc.set_editor_property("fog_density", 0.012)
    fc.set_editor_property("fog_height_falloff", 0.06)
    fc.set_editor_property("start_distance", 1500.0)
    fc.set_editor_property("fog_inscattering_luminance", unreal.LinearColor(0.45, 0.55, 0.65, 1.0))
    second = fc.get_editor_property("second_fog_data")
    second.set_editor_property("fog_density", 0.04)
    second.set_editor_property("fog_height_falloff", 0.4)
    second.set_editor_property("fog_height_offset", -1500.0)
    fc.set_editor_property("second_fog_data", second)
    fc.set_editor_property("enable_volumetric_fog", False)  # too costly for the console budget
    log(f"height fog at z {VALLEY_Z:.0f}, denser valley layer")

    ppv = spawn(unreal.PostProcessVolume, PPV_LABEL)
    ppv.set_editor_property("unbound", True)
    s = ppv.get_editor_property("settings")
    for prop, value in [
        ("auto_exposure_min_brightness", 0.6), ("auto_exposure_max_brightness", 2.0),
        ("auto_exposure_bias", -0.3),
        ("color_saturation", unreal.Vector4(1.0, 1.0, 1.0, 1.12)),
        ("color_contrast", unreal.Vector4(1.0, 1.0, 1.0, 0.92)),
        ("bloom_intensity", 0.4),
    ]:
        s.set_editor_property("override_" + prop, True)
        s.set_editor_property(prop, value)
    ppv.set_editor_property("settings", s)
    log("post process: exposure range, softer contrast, +12% saturation")

    unreal.EditorLoadingAndSavingUtils.save_dirty_packages(True, True)  # map too: actors live in World Partition packages


main()
