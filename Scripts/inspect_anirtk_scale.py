import bpy
bpy.ops.wm.open_mainfile(filepath=r"C:\Users\Admin\Desktop\anirtk.blend")
OUT = r"D:\UrealEngie\gameBaseFatapro\Saved\inspect_anirtk_scale.txt"
lines = []
for obj in bpy.data.objects:
    ev = obj.evaluated_get(bpy.context.evaluated_depsgraph_get())
    lines.append("%s scale=%s eval_scale=%s" % (obj.name, tuple(round(v,5) for v in obj.scale), tuple(round(v,5) for v in ev.scale)))
open(OUT, "w", encoding="utf-8").write("\n".join(lines) + "\n")
print("\n".join(lines))