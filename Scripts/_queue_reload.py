# -*- coding: utf-8 -*-
path = r"D:\UrealEngie\gameBaseFatapro\Saved\ue_py_queue.txt"
cmd = 'exec(open(r"D:/UrealEngie/gameBaseFatapro/Scripts/reload_unloaded_actors.py", encoding="utf-8").read())\n'
open(path, "w", encoding="utf-8", newline="\n").write(cmd)
