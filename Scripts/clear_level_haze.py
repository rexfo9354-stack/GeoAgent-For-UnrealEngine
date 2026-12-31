# -*- coding: utf-8 -*-
"""Remove the hazy look: height fog, volumetric fog, and aerial perspective."""
import unreal

OUT = r"D:/UrealEngie/gameBaseFatapro/Saved/fog_clear.txt"
lines = []


def log(msg):
    lines.append(str(msg))
    unreal.log("FOG " + str(msg))


def flush():
    open(OUT, "w", encoding="utf-8").write("\n".join(lines))


def read_prop(obj, name):
    try:
        return True, obj.get_editor_property(name)
    except Exception:
        return False, None


def write_prop(obj, name, value):
    try:
        obj.set_editor_property(name, value)
        return True
    except Exception as exc:
        log("set %s failed %s" % (name, exc))
        return False


FLOAT_NAMES = (
    "fog",
    "Fog",
    "fog_density",
    "FogDensity",
    "height_fog_density",
    "base_fog_density",
    "second_fog_density",
    "SecondFogDensity",
    "dust",
    "dust_amount",
    "DustAmount",
    "aerial_perspective",
    "aerial_perspective_intensity",
)
BOOL_NAMES = (
    "volumetric_fog",
    "VolumetricFog",
    "use_volumetric_fog",
    "enable_volumetric_fog",
    "foggy",
)


actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
uds = None
fogs = []
atmos = []
for actor in actors:
    try:
        cls = actor.get_class().get_name()
    except Exception:
        continue
    if cls == "Ultra_Dynamic_Sky_C":
        uds = actor
    try:
        fogs.extend(actor.get_components_by_class(unreal.ExponentialHeightFogComponent))
    except Exception:
        pass
    try:
        atmos.extend(actor.get_components_by_class(unreal.SkyAtmosphereComponent))
    except Exception:
        pass

log("uds %s fogs %d atmos %d" % (uds.get_actor_label() if uds else "none", len(fogs), len(atmos)))

if uds is not None:
    for name in FLOAT_NAMES + BOOL_NAMES:
        ok, value = read_prop(uds, name)
        if ok:
            log("UDS %s = %s" % (name, value))

for index, comp in enumerate(fogs):
    for name in (
        "fog_density",
        "second_fog_density",
        "volumetric_fog",
        "fog_max_opacity",
        "start_distance",
        "fog_height_falloff",
        "volumetric_fog_distance",
        "volumetric_fog_extinction_scale",
    ):
        ok, value = read_prop(comp, name)
        if ok:
            log("before fog[%d] %s = %s" % (index, name, value))

for index, comp in enumerate(atmos):
    for name in (
        "aerial_pespective_view_distance_scale",
        "height_fog_contribution",
        "aerial_perspective_start_depth",
    ):
        ok, value = read_prop(comp, name)
        if ok:
            log("before atmo[%d] %s = %s" % (index, name, value))
flush()


def apply():
    if uds is not None:
        for name in FLOAT_NAMES:
            ok, value = read_prop(uds, name)
            if ok and isinstance(value, (int, float)):
                write_prop(uds, name, 0.0)
                log("cleared UDS %s" % name)
        for name in BOOL_NAMES:
            ok, value = read_prop(uds, name)
            if ok and isinstance(value, bool):
                write_prop(uds, name, False)
                log("cleared UDS %s" % name)
    for comp in fogs:
        write_prop(comp, "fog_density", 0.0)
        write_prop(comp, "second_fog_density", 0.0)
        write_prop(comp, "fog_max_opacity", 0.0)
        write_prop(comp, "volumetric_fog", False)
        write_prop(comp, "volumetric_fog_extinction_scale", 0.0)
    for comp in atmos:
        write_prop(comp, "aerial_pespective_view_distance_scale", 0.0)
        write_prop(comp, "height_fog_contribution", 0.0)


try:
    with unreal.ScopedEditorTransaction("Clear level haze"):
        apply()
except Exception as exc:
    log("transaction %s" % exc)
    apply()

for index, comp in enumerate(fogs):
    ok, value = read_prop(comp, "fog_density")
    vol_ok, vol = read_prop(comp, "volumetric_fog")
    log("after fog[%d] density=%s volumetric=%s" % (index, value if ok else "?", vol if vol_ok else "?"))
for index, comp in enumerate(atmos):
    ok, value = read_prop(comp, "aerial_pespective_view_distance_scale")
    log("after atmo[%d] aerial=%s" % (index, value if ok else "?"))

try:
    unreal.EditorLoadingAndSavingUtils.save_current_level()
    log("READY saved=True")
except Exception as exc:
    log("READY saved=False %s" % exc)
flush()
