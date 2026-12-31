# -*- coding: utf-8 -*-
"""Locate Swan Lake then place relocated MAP-DS task + personnel zone."""
import runpy
import unreal

unreal.log("SWAN_PIPELINE start locate")
runpy.run_path(r"D:/UrealEngie/gameBaseFatapro/Scripts/locate_swan_lake.py", run_name="__main__")
unreal.log("SWAN_PIPELINE start place")
runpy.run_path(r"D:/UrealEngie/gameBaseFatapro/Scripts/place_swan_lake_task.py", run_name="__main__")
unreal.log("SWAN_PIPELINE done")
