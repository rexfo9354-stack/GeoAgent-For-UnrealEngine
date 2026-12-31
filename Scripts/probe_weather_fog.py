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
        label = actor.get_actor_label()
    except Exception:
        continue
    if "Weather" in cls or "Weather" in label or "Ultra_Dynamic" in cls:
        log("ACTOR %s %s" % (cls, label))
        for name in (
            "Fog",
            "Cloud Coverage",
            "Dust Amount",
            "Weather",
            "Transition Duration",
            "Random Weather Variation",
            "Change Weather",
        ):
            try:
                log("  %s = %s" % (name, actor.get_editor_property(name)))
            except Exception:
                pass

for actor in actors:
    try:
        if actor.get_class().get_name() != "Ultra_Dynamic_Sky_C":
            continue
        atmos = actor.get_components_by_class(unreal.SkyAtmosphereComponent)
    except Exception:
        continue
    for comp in atmos:
        log("mie scale=%s anisotropy=%s" % (
            comp.get_editor_property("mie_scattering_scale"),
            comp.get_editor_property("mie_anisotropy"),
        ))
open(out, "w", encoding="utf-8").write("\n".join(lines))
