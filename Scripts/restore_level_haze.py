# -*- coding: utf-8 -*-
"""Restore the haze settings cleared earlier."""
import unreal

OUT = r"D:/UrealEngie/gameBaseFatapro/Saved/fog_restore.txt"
lines = []


def log(msg):
    lines.append(str(msg))
    unreal.log("FOG " + str(msg))


def flush():
    open(OUT, "w", encoding="utf-8").write("\n".join(lines))


def write_prop(obj, name, value):
    try:
        obj.set_editor_property(name, value)
        return True
    except Exception as exc:
        log("set %s failed %s" % (name, exc))
        return False


def read_prop(obj, name):
    try:
        return obj.get_editor_property(name)
    except Exception as exc:
        return "ERR %s" % exc


FLOATS = {
    "Base Fog Density": 0.0075,
    "Cloudy Density Contribution": 0.002,
    "Dust Density Contribution": 0.7,
    "Scale Total Fog Density": 1.0,
    "Fog": 0.0,
    "Dust Amount": 0.0,
}
BOOLS = {
    "Use Volumetric Fog": False,
    "Enable Fog Inside Clouds": True,
}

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


def apply():
    for name, value in FLOATS.items():
        write_prop(uds, name, value)
    for name, value in BOOLS.items():
        write_prop(uds, name, value)
    for actor in actors:
        try:
            fogs = actor.get_components_by_class(unreal.ExponentialHeightFogComponent)
            atmos = actor.get_components_by_class(unreal.SkyAtmosphereComponent)
            label = actor.get_actor_label()
        except Exception:
            continue
        for comp in fogs:
            write_prop(comp, "fog_density", 0.0075)
            write_prop(comp, "fog_max_opacity", 1.0)
            write_prop(comp, "start_distance", 9677.4990234375)
            write_prop(comp, "fog_height_falloff", 0.08)
            write_prop(comp, "volumetric_fog_distance", 6000.0)
            write_prop(comp, "volumetric_fog_extinction_scale", 1.0)
            write_prop(comp, "enable_volumetric_fog", False)
        for comp in atmos:
            write_prop(comp, "aerial_pespective_view_distance_scale", 1.0)
            if label == "Ultra_Dynamic_Sky":
                write_prop(comp, "height_fog_contribution", 1.460280418395996)
            else:
                write_prop(comp, "height_fog_contribution", 1.0)


try:
    with unreal.ScopedEditorTransaction("Restore level haze"):
        apply()
except Exception as exc:
    log("transaction %s" % exc)
    apply()

for name in ("Base Fog Density", "Scale Total Fog Density", "Cloudy Density Contribution", "Dust Density Contribution", "Fog", "Enable Fog Inside Clouds"):
    log("uds %s=%s" % (name, read_prop(uds, name)))
for actor in actors:
    try:
        fogs = actor.get_components_by_class(unreal.ExponentialHeightFogComponent)
        atmos = actor.get_components_by_class(unreal.SkyAtmosphereComponent)
        label = actor.get_actor_label()
    except Exception:
        continue
    for comp in fogs:
        log("fog density=%s opacity=%s extinction=%s" % (
            read_prop(comp, "fog_density"),
            read_prop(comp, "fog_max_opacity"),
            read_prop(comp, "volumetric_fog_extinction_scale"),
        ))
    for comp in atmos:
        log("atmo %s aerial=%s contrib=%s" % (
            label,
            read_prop(comp, "aerial_pespective_view_distance_scale"),
            read_prop(comp, "height_fog_contribution"),
        ))

try:
    unreal.EditorLoadingAndSavingUtils.save_current_level()
    log("READY saved=True")
except Exception as exc:
    log("READY saved=False %s" % exc)
flush()
