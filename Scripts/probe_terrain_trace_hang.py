# -*- coding: utf-8 -*-
"""Find which terrain-trace step hangs the editor."""
import unreal

STATUS = r"D:\UrealEngie\gameBaseFatapro\Saved\probe_terrain_trace_hang.txt"


def log(msg):
    unreal.log("TRACE_HANG " + str(msg))
    with open(STATUS, "a", encoding="utf-8") as handle:
        handle.write(str(msg) + "\n")


class Probe(object):
    def __init__(self):
        self.phase = 0
        self.wait = 0
        self.world = None
        self.terrain = None
        self.mesh = None
        self.google = []
        self.saved = []
        self.handle = None

    def start(self):
        open(STATUS, "w", encoding="utf-8").write("")
        log("begin")
        self.handle = unreal.register_slate_post_tick_callback(self.tick)

    def tick(self, dt):
        try:
            self.step()
        except Exception as exc:
            log("error phase %d %s" % (self.phase, exc))
            self.finish()

    def finish(self):
        for comp, old in self.saved:
            try:
                comp.set_collision_enabled(old)
            except Exception:
                pass
        log("DONE")
        if self.handle is not None:
            try:
                unreal.unregister_slate_post_tick_callback(self.handle)
            except Exception:
                pass
            self.handle = None

    def trace(self, tag, ignore):
        loc = self.mesh.get_actor_location()
        origin, extent = self.mesh.get_actor_bounds(False)
        bottom = origin.z - extent.z
        start = unreal.Vector(loc.x, loc.y, bottom + 120000.0)
        end = unreal.Vector(loc.x, loc.y, bottom - 120000.0)
        log("trace_begin %s" % tag)
        hit = unreal.SystemLibrary.line_trace_single(
            self.world,
            start,
            end,
            unreal.TraceTypeQuery.TRACE_TYPE_QUERY1,
            True,
            ignore,
            unreal.DrawDebugTrace.NONE,
            True,
        )
        if hit is None:
            log("trace_end %s none" % tag)
            return
        data = hit.to_tuple()
        actor = data[9]
        label = ""
        try:
            label = actor.get_actor_label() if actor else ""
        except Exception:
            label = ""
        log("trace_end %s blocking=%s z=%s actor=%s" % (
            tag, data[0], getattr(data[5], "z", None), label
        ))

    def step(self):
        if self.phase == 0:
            self.wait += 1
            actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
            meshes = []
            self.google = []
            self.terrain = None
            for actor in actors:
                cls = actor.get_class().get_name()
                label = actor.get_actor_label() or ""
                if cls == "Cesium3DTileset" and "Terrain" in label:
                    self.terrain = actor
                elif cls == "Cesium3DTileset":
                    self.google.append(actor)
                elif label.startswith("Shape") and cls == "StaticMeshActor":
                    meshes.append(actor)
            log("loaded meshes %d terrain %s" % (len(meshes), bool(self.terrain)))
            if len(meshes) < 6500 or not self.terrain:
                if self.wait > 2400:
                    log("READY failed load")
                    self.finish()
                return
            self.world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
            self.mesh = sorted(meshes, key=lambda a: a.get_actor_label() or "")[0]
            log("probe_mesh %s" % self.mesh.get_actor_label())
            self.phase = 1
            return
        if self.phase == 1:
            self.trace("asis_no_ignore", [])
            self.phase = 2
            return
        if self.phase == 2:
            self.trace("asis_ignore_google", self.google)
            self.phase = 3
            return
        if self.phase == 3:
            log("disable_begin")
            actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
            for actor in actors:
                label = actor.get_actor_label() or ""
                if not label.startswith("Shape") or actor.get_class().get_name() != "StaticMeshActor":
                    continue
                for comp in actor.get_components_by_class(unreal.PrimitiveComponent):
                    try:
                        old = comp.get_collision_enabled()
                    except Exception:
                        continue
                    self.saved.append((comp, old))
                    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
            log("disable_done %d" % len(self.saved))
            self.phase = 4
            return
        if self.phase == 4:
            self.trace("nocollision_ignore_google", self.google)
            self.phase = 5
            return
        if self.phase == 5:
            loc = self.mesh.get_actor_location()
            cam = unreal.Vector(loc.x, loc.y, loc.z + 90000.0)
            rot = unreal.MathLibrary.find_look_at_rotation(cam, loc)
            log("camera_begin")
            unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).set_level_viewport_camera_info(cam, rot)
            log("camera_done")
            self.wait = 0
            self.phase = 6
            return
        if self.phase == 6:
            self.wait += 1
            if self.wait < 90:
                return
            self.trace("after_camera", self.google)
            self.phase = 7
            return
        if self.phase == 7:
            log("restore_begin")
            for comp, old in self.saved:
                try:
                    comp.set_collision_enabled(old)
                except Exception:
                    pass
            self.saved = []
            log("restore_done")
            log("READY")
            self.finish()


PROBE = Probe()
unreal._terrain_trace_hang_probe = PROBE
PROBE.start()
