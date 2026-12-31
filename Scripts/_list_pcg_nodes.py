# -*- coding: utf-8 -*-
import os
root = r"D:\ProgramFiles\Epic Games\UE_5.3\Engine\Plugins\Experimental\PCG\Source"
out = []
for dirpath, dirs, files in os.walk(root):
    for name in files:
        if not name.endswith(".h"):
            continue
        path = os.path.join(dirpath, name)
        text = open(path, encoding="utf-8", errors="replace").read()
        if "GetDefaultNodeName" not in text:
            continue
        for line in text.splitlines():
            if "GetDefaultNodeName" in line and "TEXT" in line:
                out.append(line.strip())
open(r"D:\UrealEngie\gameBaseFatapro\Data\ShushanPCG\pcg_node_names.txt", "w", encoding="utf-8").write("\n".join(out))
print("\n".join(out))
