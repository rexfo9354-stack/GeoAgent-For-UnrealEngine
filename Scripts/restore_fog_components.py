# -*- coding: utf-8 -*-
"""See which sky properties are still zero, then push fog opacity and aerial perspective."""
import unreal

OUT = r"D:/UrealEngie/gameBaseFatapro/Saved/fog_restore.txt"
NAMES = r"D:/UrealEngie/gameBaseFatapro/Saved/uds_names.txt"
lines = []


def log(msg):
    lines.append(str(msg))
    unreal.log("FOG " + str(msg))


def flush():
    open(OUT, "w", encoding="utf-8").write("\n".join(lines))


actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
uds = None
for actor in actors:
    try:
        if actor.get_class().get_name() == "Ultra_Dynamic_Sky_C":
            uds = actor
            break
    except Exception:
        continue

keys = ("fog", "aerial", "dust", "opacity", "mie", "perspective", "atmos")
kept = 0
for name in open(NAMES, encoding="utf-8"):
    name = name.strip()
    if not name or not any(key in name.lower() for key in keys):
        continue
    try:
        value = uds.get_editor_property(name)
    except Exception:
        continue
    if isinstance(value, (bool, int, float)):
        log("prop %s = %s" % (name, value))
        kept += 1
log("matched %d" % kept)

fog = uds.get_component_by_class(unreal.ExponentialHeightFogComponent)
atmo = uds.get_component_by_class(unreal.SkyAtmosphereComponent)
if fog is not None:
    try:
        fog.set_fog_max_opacity(1.0)
        fog.set_fog_density(0.0075)
    except Exception as exc:
        log("setter %s" % exc)
    log("after setter opacity=%s density=%s" % (
        fog.get_editor_property("fog_max_opacity"),
        fog.get_editor_property("fog_density"),
    ))
if atmo is not None:
    try:
        atmo.set_aerial_pespective_view_distance_scale(1.0)
    except Exception as exc:
        log("aerial setter %s" % exc)
    log("after setter aerial=%s" % atmo.get_editor_property("aerial_pespective_view_distance_scale"))

for fn in ("update_active_variables", "refresh_sky", "set_fog_component"):
    method = getattr(uds, fn, None)
    if not callable(method):
        log("no fn %s" % fn)
        continue
    try:
        method()
        log("called %s" % fn)
    except Exception as exc:
        log("call %s %s" % (fn, exc))
    if fog is not None:
        log("post %s opacity=%s density=%s" % (
            fn,
            fog.get_editor_property("fog_max_opacity"),
            fog.get_editor_property("fog_density"),
        ))
    if atmo is not None:
        log("post %s aerial=%s" % (fn, atmo.get_editor_property("aerial_pespective_view_distance_scale")))

try:
    unreal.EditorLoadingAndSavingUtils.save_current_level()
    log("READY saved=True")
except Exception as exc:
    log("READY saved=False %s" % exc)
flush()
