# -*- coding: utf-8 -*-
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_fbx_normal_enums.txt"


def log(msg):
    unreal.log("FBX_ENUM " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


open(STATUS, "w", encoding="utf-8").write("")
log("begin")
for name in ("FBXNormalGenerationMethod", "FBXNormalImportMethod", "FbxNormalImportMethod"):
    cls = getattr(unreal, name, None)
    log("cls %s %s" % (name, bool(cls)))
    if cls:
        vals = [x for x in dir(cls) if x[:1].isupper() or x.startswith("FBX")]
        log("vals %s %s" % (name, ",".join(vals)))
log("DONE")
