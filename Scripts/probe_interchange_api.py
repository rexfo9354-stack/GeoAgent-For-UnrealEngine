import unreal
OUT = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_interchange_api.txt"
open(OUT, "w", encoding="utf-8").write("")
def log(msg):
    with open(OUT, "a", encoding="utf-8") as h:
        h.write(str(msg) + "\n")
    unreal.log("PROBE_IC " + str(msg))

names = [n for n in dir(unreal) if "nterchange" in n or "ImportAsset" in n]
log("classes " + ",".join(names))
for cls_name in ("InterchangeGenericAssetsPipeline", "InterchangeGenericMeshPipeline", "InterchangeGenericAnimationPipeline", "InterchangeGenericCommonMeshesProperties", "InterchangeGenericCommonSkeletalMeshesAndAnimationsProperties", "ImportAssetParameters", "InterchangeManager"):
    cls = getattr(unreal, cls_name, None)
    log("HAS %s %s" % (cls_name, bool(cls)))
    if not cls:
        continue
    try:
        obj = cls()
        props = [p for p in dir(obj) if not p.startswith("_")]
        log("  props %s" % ",".join(props[:80]))
    except Exception as exc:
        log("  construct %s" % exc)
        try:
            props = [p for p in dir(cls) if not p.startswith("_")]
            log("  clsprops %s" % ",".join(props[:80]))
        except Exception as exc2:
            log("  clsprops fail %s" % exc2)
log("DONE")