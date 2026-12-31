# -*- coding: utf-8 -*-
import os
root = r"D:\ProgramFiles\Epic Games\UE_5.3\Engine\Plugins\Experimental\PythonScriptPlugin"
hits = []
for dirpath, dirs, files in os.walk(root):
    for name in files:
        if not name.endswith((".cpp", ".h", ".py")):
            continue
        path = os.path.join(dirpath, name)
        try:
            text = open(path, encoding="utf-8", errors="replace").read()
        except Exception:
            continue
        if "StructureEditor" in text or "UserDefinedStruct" in text:
            hits.append(path)
print("\n".join(hits) if hits else "none")
