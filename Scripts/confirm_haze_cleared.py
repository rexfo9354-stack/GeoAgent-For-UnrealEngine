# -*- coding: utf-8 -*-
import unreal
out = r"D:/UrealEngie/gameBaseFatapro/Saved/fog_clear.txt"
lines = []

def log(msg):
    lines.append(str(msg))
    unreal.log("FOG " + str(msg))

actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
for actor in actors:
    try:
        cls = actor.get_class().get_name()
    except Exception:
        continue
    if cls == "Ultra_Dynamic_Sky_C":
        for name in ("Base Fog Density", "Scale Total Fog Density", "Cloudy Density Contribution", "Fog", "Height Fog Density"):
            try:
                log("uds %s=%s" % (name, actor.get_editor_property(name)))
            except Exception as exc:
                log("uds %s ERR %s" % (name, exc))
    try:
        fogs = actor.get_components_by_class(unreal.ExponentialHeightFogComponent)
        atmos = actor.get_components_by_class(unreal.SkyAtmosphereComponent)
    except Exception:
        continue
    for comp in fogs:
        log("fog density=%s opacity=%s volumetric=%s" % (
            comp.get_editor_property("fog_density"),
            comp.get_editor_property("fog_max_opacity"),
            comp.get_editor_property("enable_volumetric_fog"),
        ))
    for comp in atmos:
        log("atmo %s aerial=%s contrib=%s" % (
            actor.get_actor_label(),
            comp.get_editor_property("aerial_pespective_view_distance_scale"),
            comp.get_editor_property("height_fog_contribution"),
        ))
open(out, "w", encoding="utf-8").write("\n".join(lines))
