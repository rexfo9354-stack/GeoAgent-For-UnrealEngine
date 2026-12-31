# -*- coding: utf-8 -*-
import os
root = r"D:\ProgramFiles\Epic Games\UE_5.3\Engine\Plugins\Experimental\PCG\Source"
for dirpath, dirs, files in os.walk(root):
    for name in files:
        if "Partition" in name:
            print(os.path.join(dirpath, name))
