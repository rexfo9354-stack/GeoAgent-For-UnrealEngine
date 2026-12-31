# -*- coding: utf-8 -*-
import os
root = r"D:\ProgramFiles\Epic Games\UE_5.3\Engine\Source\Editor"
needles = ("AddVariableDescription", "class UUserDefinedStruct", "class UStructureFactory")
for dirpath, dirs, files in os.walk(root):
    for name in files:
        if not name.endswith(".h"):
            continue
        if "Struct" not in name and "Structure" not in name:
            continue
        path = os.path.join(dirpath, name)
        try:
            text = open(path, encoding="utf-8", errors="replace").read()
        except Exception:
            continue
        if "UCLASS" in text and ("UserDefinedStruct" in text or "StructureFactory" in text or "AddVariable" in text):
            print(path)
