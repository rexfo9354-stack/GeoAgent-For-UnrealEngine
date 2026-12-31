# -*- coding: utf-8 -*-
import unreal
out = r"D:/UrealEngie/gameBaseFatapro/Saved/uds_class.txt"
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
lines = []
for actor in actors:
    try:
        if actor.get_class().get_name() != "Ultra_Dynamic_Sky_C":
            continue
    except Exception:
        continue
    lines.append(actor.get_class().get_path_name())
    lines.append(actor.get_package().get_name())
    lines.append(actor.get_path_name())
    break
open(out, "w", encoding="utf-8").write("\n".join(lines))
unreal.log("UDSCLASS " + " | ".join(lines))
