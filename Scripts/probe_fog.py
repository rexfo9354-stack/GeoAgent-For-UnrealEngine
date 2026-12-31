# -*- coding: utf-8 -*-
"""Dump Ultra Dynamic Sky and height-fog settings that cause haze."""
import unreal

OUT = r"D:/UrealEngie/gameBaseFatapro/Saved/fog_probe.txt"
lines = []


def log(msg):
    lines.append(str(msg))
    unreal.log("FOG " + str(msg))


def flush():
    open(OUT, "w", encoding="utf-8").write("\n".join(lines))


actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
sky = None
for actor in actors:
    try:
        cls = actor.get_class().get_name()
    except Exception:
        continue
    if cls == "Ultra_Dynamic_Sky_C":
        sky = actor
    if "Fog" in cls or "fog" in (actor.get_actor_label() or "").lower():
        log("ACTOR %s %s" % (cls, actor.get_actor_label()))

if sky is None:
    log("NO UDS")
    flush()
    raise SystemExit(0)

log("UDS %s" % sky.get_actor_label())
try:
    comps = sky.get_components_by_class(unreal.ActorComponent)
except Exception:
    comps = []
for comp in comps:
    log("COMP %s" % comp.get_class().get_name())

keys = ("fog", "haze", "mist", "aerial", "cloud", "density", "atmos", "scatter", "opacity", "volumetric")
names = []
try:
    names = list(sky.get_editor_property_names()) if False else []
except Exception:
    names = []

# Blueprint variables are editor properties. Walk the class fields via dir-like access.
found = []
for name in dir(sky):
    low = name.lower()
    if any(key in low for key in keys):
        found.append(name)
log("dir_hits %d" % len(found))
for name in sorted(found):
    if name.startswith("_"):
        continue
    try:
        value = sky.get_editor_property(name)
    except Exception:
        try:
            value = getattr(sky, name)
        except Exception as exc:
            value = "ERR %s" % exc
    text = str(value)
    if len(text) > 180:
        text = text[:180]
    log("%s = %s" % (name, text))

atmo = None
for actor in actors:
    try:
        if actor.get_class().get_name() == "SkyAtmosphere":
            atmo = actor.get_component_by_class(unreal.SkyAtmosphereComponent)
            break
    except Exception:
        continue
if atmo is not None:
    for name in (
        "aerial_pespective_view_distance_scale",
        "height_fog_contribution",
        "aerial_perspective_start_depth",
        "mie_scattering_scale",
        "mie_anisotropy",
        "rayleigh_scattering_scale",
    ):
        try:
            log("ATMO %s = %s" % (name, atmo.get_editor_property(name)))
        except Exception as exc:
            log("ATMO %s ERR %s" % (name, exc))
flush()
