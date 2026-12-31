# -*- coding: utf-8 -*-
"""Turn off Ultra Dynamic Sky's fog sources so the haze does not come back."""
import unreal

OUT = r"D:/UrealEngie/gameBaseFatapro/Saved/fog_clear.txt"
lines = []


def log(msg):
    text = str(msg)
    lines.append(text)
    unreal.log("FOG " + text)


def flush():
    open(OUT, "w", encoding="utf-8").write("\n".join(lines))


def read_prop(obj, name):
    try:
        return obj.get_editor_property(name)
    except Exception as exc:
        return "ERR %s" % exc


def write_prop(obj, name, value):
    try:
        obj.set_editor_property(name, value)
        return True
    except Exception as exc:
        log("set %s failed %s" % (name, exc))
        return False


ZERO_FLOATS = (
    "Base Fog Density",
    "Cloudy Density Contribution",
    "Dust Density Contribution",
    "Scale Total Fog Density",
    "Sky Atmosphere Fog Contribution",
    "Height Fog Density",
    "Fog",
)
FALSE_BOOLS = (
    "Use Volumetric Fog",
    "Enable Fog Inside Clouds",
)

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
uds = None
for actor in actors:
    try:
        if actor.get_class().get_name() == "Ultra_Dynamic_Sky_C":
            uds = actor
            break
    except Exception:
        continue

if uds is None:
    log("FAIL no Ultra Dynamic Sky")
    flush()
    raise SystemExit(0)

for name in ZERO_FLOATS + FALSE_BOOLS + (
    "Dust Amount",
    "Fog Density Daytime Multiplier",
    "Fog Density Nighttime Multiplier",
    "Cloud Coverage",
):
    log("before %s = %s" % (name, read_prop(uds, name)))

for comp in uds.get_components_by_class(unreal.PostProcessComponent):
    settings = read_prop(comp, "settings")
    log("post blend=%s unbound=%s" % (read_prop(comp, "blend_weight"), read_prop(comp, "unbound")))
    if not str(settings).startswith("ERR"):
        weighted = read_prop(settings, "weighted_blendables")
        log("blendables %s" % weighted)

def apply():
    for name in ZERO_FLOATS:
        value = read_prop(uds, name)
        if isinstance(value, float):
            write_prop(uds, name, 0.0)
            log("zero %s" % name)
    for name in FALSE_BOOLS:
        value = read_prop(uds, name)
        if isinstance(value, bool):
            write_prop(uds, name, False)
            log("off %s" % name)
    for comp in uds.get_components_by_class(unreal.ExponentialHeightFogComponent):
        write_prop(comp, "fog_density", 0.0)
        write_prop(comp, "fog_max_opacity", 0.0)
        write_prop(comp, "enable_volumetric_fog", False)
    for actor in actors:
        try:
            comps = actor.get_components_by_class(unreal.SkyAtmosphereComponent)
        except Exception:
            continue
        for comp in comps:
            write_prop(comp, "aerial_pespective_view_distance_scale", 0.0)
            write_prop(comp, "height_fog_contribution", 0.0)

try:
    with unreal.ScopedEditorTransaction("Clear Ultra Dynamic Sky haze"):
        apply()
except Exception as exc:
    log("transaction %s" % exc)
    apply()

for comp in uds.get_components_by_class(unreal.ExponentialHeightFogComponent):
    log("after density=%s opacity=%s volumetric=%s" % (
        read_prop(comp, "fog_density"),
        read_prop(comp, "fog_max_opacity"),
        read_prop(comp, "enable_volumetric_fog"),
    ))
for actor in actors:
    try:
        comps = actor.get_components_by_class(unreal.SkyAtmosphereComponent)
    except Exception:
        continue
    for comp in comps:
        log("after aerial %s = %s contrib %s" % (
            actor.get_actor_label(),
            read_prop(comp, "aerial_pespective_view_distance_scale"),
            read_prop(comp, "height_fog_contribution"),
        ))

try:
    unreal.EditorLoadingAndSavingUtils.save_current_level()
    log("READY saved=True")
except Exception as exc:
    log("READY saved=False %s" % exc)
flush()
