import unreal

unreal.log("SHUSHAN_PCG ustruct %s factory %s" % (
    hasattr(unreal, "ustruct"),
    hasattr(unreal, "StructureFactory"),
))
if hasattr(unreal, "ustruct"):
    try:
        @unreal.ustruct()
        class ShushanRowProbe(unreal.StructBase):
            pass
        unreal.log("SHUSHAN_PCG ustruct ok %s" % ShushanRowProbe)
    except Exception as exc:
        unreal.log_warning("SHUSHAN_PCG ustruct fail %s" % exc)
